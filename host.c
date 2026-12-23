/*
// MediaTek MT6260/MT6261 firmware dumper for Linux.
//
// sudo modprobe ftdi_sio
// echo 0e8d 0003 | sudo tee /sys/bus/usb-serial/drivers/generic/new_id
// make && sudo ./mtk_dump [options] commands...
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS
// OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
*/

#define _GNU_SOURCE 1

#include <stdlib.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <signal.h>

#ifndef LIBUSB_DETACH
/* detach the device from crappy kernel drivers */
#define LIBUSB_DETACH 1
#endif

#if USE_LIBUSB
#include <libusb-1.0/libusb.h>
#else
#include <termios.h>
#include <fcntl.h>
#include <poll.h>
#endif
#include <unistd.h>

#include "mtk_cmd.h"
#include "clock_host.h"

static void print_mem(FILE *f, const uint8_t *buf, size_t len) {
	size_t i; int a, j, n;
	for (i = 0; i < len; i += 16) {
		n = len - i;
		if (n > 16) n = 16;
		for (j = 0; j < n; j++) fprintf(f, "%02x ", buf[i + j]);
		for (; j < 16; j++) fprintf(f, "   ");
		fprintf(f, " |");
		for (j = 0; j < n; j++) {
			a = buf[i + j];
			fprintf(f, "%c", a > 0x20 && a < 0x7f ? a : '.');
		}
		fprintf(f, "|\n");
	}
}

__attribute__((unused))
static void print_string(FILE *f, uint8_t *buf, size_t n) {
	size_t i; int a, b = 0;
	fprintf(f, "\"");
	for (i = 0; i < n; i++) {
		a = buf[i]; b = 0;
		switch (a) {
		case '"': case '\\': b = a; break;
		case 0: b = '0'; break;
		case '\b': b = 'b'; break;
		case '\t': b = 't'; break;
		case '\n': b = 'n'; break;
		case '\f': b = 'f'; break;
		case '\r': b = 'r'; break;
		}
		if (b) fprintf(f, "\\%c", b);
		else if (a >= 32 && a < 127) fprintf(f, "%c", a);
		else fprintf(f, "\\x%02x", a);
	}
	fprintf(f, "\"\n");
}

#define ERR_EXIT(...) \
	do { fprintf(stderr, __VA_ARGS__); exit(1); } while (0)

#define DBG_LOG(...) fprintf(stderr, __VA_ARGS__)

#define RECV_BUF_LEN 1024
#define TEMP_BUF_LEN 1024

typedef struct {
	uint8_t *recv_buf, *buf;
#if USE_LIBUSB
	libusb_device_handle *dev_handle;
	int endp_in, endp_out;
#else
	int serial;
#endif
	int flags, recv_len, recv_pos, nread;
	int verbose, timeout;
} usbio_t;

#if USE_LIBUSB
static void find_endpoints(libusb_device_handle *dev_handle, int result[2]) {
	int endp_in = -1, endp_out = -1;
	int i, k, err;
	//struct libusb_device_descriptor desc;
	struct libusb_config_descriptor *config;
	libusb_device *device = libusb_get_device(dev_handle);
	if (!device)
		ERR_EXIT("libusb_get_device failed\n");
	//if (libusb_get_device_descriptor(device, &desc) < 0)
	//	ERR_EXIT("libusb_get_device_descriptor failed");
	err = libusb_get_config_descriptor(device, 0, &config);
	if (err < 0)
		ERR_EXIT("libusb_get_config_descriptor failed : %s\n", libusb_error_name(err));

	for (k = 0; k < config->bNumInterfaces; k++) {
		const struct libusb_interface *interface;
		const struct libusb_interface_descriptor *interface_desc;
		int claim = 0;
		interface = config->interface + k;
		if (interface->num_altsetting < 1) continue;
		interface_desc = interface->altsetting + 0;
		for (i = 0; i < interface_desc->bNumEndpoints; i++) {
			const struct libusb_endpoint_descriptor *endpoint;
			endpoint = interface_desc->endpoint + i;
			if (endpoint->bmAttributes == 2) {
				int addr = endpoint->bEndpointAddress;
				err = 0;
				if (addr & 0x80) {
					if (endp_in >= 0) ERR_EXIT("more than one endp_in\n");
					endp_in = addr;
					claim = 1;
				} else {
					if (endp_out >= 0) ERR_EXIT("more than one endp_out\n");
					endp_out = addr;
					claim = 1;
				}
			}
		}
		if (claim) {
			i = interface_desc->bInterfaceNumber;
#if LIBUSB_DETACH
			err = libusb_kernel_driver_active(dev_handle, i);
			if (err > 0) {
				DBG_LOG("kernel driver is active, trying to detach\n");
				err = libusb_detach_kernel_driver(dev_handle, i);
				if (err < 0)
					ERR_EXIT("libusb_detach_kernel_driver failed : %s\n", libusb_error_name(err));
			}
#endif
			err = libusb_claim_interface(dev_handle, i);
			if (err < 0)
				ERR_EXIT("libusb_claim_interface failed : %s\n", libusb_error_name(err));
			break;
		}
	}
	if (endp_in < 0) ERR_EXIT("endp_in not found\n");
	if (endp_out < 0) ERR_EXIT("endp_out not found\n");
	libusb_free_config_descriptor(config);

	//DBG_LOG("USB endp_in=%02x, endp_out=%02x\n", endp_in, endp_out);

	result[0] = endp_in;
	result[1] = endp_out;
}
#else
static void init_serial(int serial) {
	struct termios tty = { 0 };

	// B921600
	cfsetispeed(&tty, B115200);
	cfsetospeed(&tty, B115200);

	tty.c_cflag = CS8 | CLOCAL | CREAD;
	tty.c_iflag = IGNPAR;
	tty.c_oflag = 0;
	tty.c_lflag = 0;

	tty.c_cc[VMIN] = 1;
	tty.c_cc[VTIME] = 0;

	tcflush(serial, TCIFLUSH);
	tcsetattr(serial, TCSANOW, &tty);
}
#endif

#if USE_LIBUSB
static usbio_t* usbio_init(libusb_device_handle *dev_handle, int flags) {
#else
static usbio_t* usbio_init(int serial, int flags) {
#endif
	uint8_t *p; usbio_t *io;

#if USE_LIBUSB
	int endpoints[2];
	find_endpoints(dev_handle, endpoints);
#else
	init_serial(serial);
	// fcntl(serial, F_SETFL, FNDELAY);
	tcflush(serial, TCIOFLUSH);
#endif

	p = (uint8_t*)malloc(sizeof(usbio_t) + RECV_BUF_LEN + TEMP_BUF_LEN);
	io = (usbio_t*)p; p += sizeof(usbio_t);
	if (!p) ERR_EXIT("malloc failed\n");
	io->flags = flags;
#if USE_LIBUSB
	io->dev_handle = dev_handle;
	io->endp_in = endpoints[0];
	io->endp_out = endpoints[1];
#else
	io->serial = serial;
#endif
	io->recv_len = 0;
	io->recv_pos = 0;
	io->recv_buf = p; p += RECV_BUF_LEN;
	io->buf = p;
	io->verbose = 0;
	io->timeout = 1000;
	return io;
}

static void usbio_free(usbio_t* io) {
	if (!io) return;
#if USE_LIBUSB
	libusb_close(io->dev_handle);
#else
	close(io->serial);
#endif
	free(io);
}

#define WRITE16_BE(p, a) do { \
	((uint8_t*)(p))[0] = (a) >> 8; \
	((uint8_t*)(p))[1] = (uint8_t)(a); \
} while (0)

#define WRITE32_BE(p, a) do { \
	((uint8_t*)(p))[0] = (a) >> 24; \
	((uint8_t*)(p))[1] = (a) >> 16; \
	((uint8_t*)(p))[2] = (a) >> 8; \
	((uint8_t*)(p))[3] = (uint8_t)(a); \
} while (0)

#define WRITE16_LE(p, a) do { \
	((uint8_t*)(p))[0] = (uint8_t)(a); \
	((uint8_t*)(p))[1] = (a) >> 8; \
} while (0)

#define WRITE32_LE(p, a) do { \
	uint8_t *_p = (p); \
	uint32_t _t = (a); \
	_p[0] = _t; \
	_p[1] = _t >> 8; \
	_p[2] = _t >> 16; \
	_p[3] = _t >> 24; \
} while (0)

#define READ16_BE(p) ( \
	((uint8_t*)(p))[0] << 8 | \
	((uint8_t*)(p))[1])

#define READ32_BE(p) ( \
	((uint8_t*)(p))[0] << 24 | \
	((uint8_t*)(p))[1] << 16 | \
	((uint8_t*)(p))[2] << 8 | \
	((uint8_t*)(p))[3])

#define READ16_LE(p) ( \
	((uint8_t*)(p))[1] << 8 | \
	((uint8_t*)(p))[0])

#define READ32_LE(p) ( \
	((uint8_t*)(p))[3] << 24 | \
	((uint8_t*)(p))[2] << 16 | \
	((uint8_t*)(p))[1] << 8 | \
	((uint8_t*)(p))[0])

static int usb_send(usbio_t *io, const void *data, int len) {
	const uint8_t *buf = (const uint8_t*)data;
	int ret;

	if (!buf) buf = io->buf;
	if (!len) ERR_EXIT("empty message\n");
	if (io->verbose >= 2) {
		DBG_LOG("send (%d):\n", len);
		print_mem(stderr, buf, len);
	}

#if USE_LIBUSB
	{
		int err = libusb_bulk_transfer(io->dev_handle,
				io->endp_out, (uint8_t*)buf, len, &ret, io->timeout);
		if (err < 0)
			ERR_EXIT("usb_send failed : %s\n", libusb_error_name(err));
	}
#else
	ret = write(io->serial, buf, len);
#endif
	if (ret != len)
		ERR_EXIT("usb_send failed (%d / %d)\n", ret, len);

#if !USE_LIBUSB
	tcdrain(io->serial);
	// usleep(1000);
#endif
	return ret;
}

static int usb_recv(usbio_t *io, int plen) {
	int a, pos, len, nread = 0;
	if (plen > TEMP_BUF_LEN)
		ERR_EXIT("target length too long\n");

	len = io->recv_len;
	pos = io->recv_pos;
	while (nread < plen) {
		if (pos >= len) {
#if USE_LIBUSB
			int err = libusb_bulk_transfer(io->dev_handle, io->endp_in, io->recv_buf, RECV_BUF_LEN, &len, io->timeout);
			if (err == LIBUSB_ERROR_NO_DEVICE)
				ERR_EXIT("connection closed\n");
			else if (err == LIBUSB_ERROR_TIMEOUT) break;
			else if (err < 0)
				ERR_EXIT("usb_recv failed : %s\n", libusb_error_name(err));
#else
			if (io->timeout >= 0) {
				struct pollfd fds = { 0 };
				fds.fd = io->serial;
				fds.events = POLLIN;
				a = poll(&fds, 1, io->timeout);
				if (a < 0) ERR_EXIT("poll failed, ret = %d\n", a);
				if (fds.revents & POLLHUP)
					ERR_EXIT("connection closed\n");
				if (!a) break;
			}
			len = read(io->serial, io->recv_buf, RECV_BUF_LEN);
#endif
			if (len < 0)
				ERR_EXIT("usb_recv failed, ret = %d\n", len);

			if (io->verbose >= 2) {
				DBG_LOG("recv (%d):\n", len);
				print_mem(stderr, io->recv_buf, len);
			}
			pos = 0;
			if (!len) break;
		}
		a = io->recv_buf[pos++];
		io->buf[nread++] = a;
	}
	io->recv_len = len;
	io->recv_pos = pos;
	io->nread = nread;
	return nread;
}

static void mtk_echo(usbio_t *io, const void *data, int len) {
	const uint8_t *ptr = (const uint8_t*)data;
	int ret;

	usb_send(io, ptr, len);
	ret = usb_recv(io, len);
	if (ret != len || memcmp(io->buf, ptr, len))
		ERR_EXIT("unexpected echo\n");
}

static void mtk_echo8(usbio_t *io, uint32_t value) {
	const uint8_t buf[1] = { value };
	mtk_echo(io, buf, sizeof(buf));
}

static void mtk_echo16(usbio_t *io, uint32_t value) {
	const uint8_t buf[2];
	WRITE16_BE(buf, value);
	mtk_echo(io, buf, sizeof(buf));
}

static void mtk_echo32(usbio_t *io, uint32_t value) {
	const uint8_t buf[4];
	WRITE32_BE(buf, value);
	mtk_echo(io, buf, sizeof(buf));
}

static uint32_t mtk_status(usbio_t *io) {
	unsigned status;
	if (usb_recv(io, 2) != 2)
		ERR_EXIT("unexpected response\n");
	status = READ16_BE(io->buf);
	if (status >= 0xff)
		ERR_EXIT("unexpected status = %d (0x%04x)\n", status, status);
	else if (status && io->verbose >= 2)
		DBG_LOG("status = %d (0x%04x)\n", status, status);

	return status;
}

static uint32_t mtk_recv8(usbio_t *io) {
	if (usb_recv(io, 1) != 1)
		ERR_EXIT("unexpected response\n");
	return io->buf[0];
}

static uint32_t mtk_recv16(usbio_t *io) {
	if (usb_recv(io, 2) != 2)
		ERR_EXIT("unexpected response\n");
	return READ16_BE(io->buf);
}

static uint32_t mtk_recv32(usbio_t *io) {
	if (usb_recv(io, 4) != 4)
		ERR_EXIT("unexpected response\n");
	return READ32_BE(io->buf);
}

static volatile sig_atomic_t gui_interrupted;
static void gui_sigint(int sig) { (void)sig; gui_interrupted=1; }

static void gui_time_packet(usbio_t *io,int mode) {
    time_t epoch=time(NULL);
    struct tm local={0};
    if(!localtime_r(&epoch,&local))
        ERR_EXIT("Could not read local time\n");
    uint8_t packet[1+CLOCK_PACKET_LEN];
    packet[0]=mode<0?0:(uint8_t)mode;
    if(!encode_clock_packet(&local,packet+1))
        ERR_EXIT("Could not encode local calendar\n");
    if(mode<0) usb_send(io,packet+1,CLOCK_PACKET_LEN);
    else usb_send(io,packet,sizeof(packet));
}

static void run_gui(usbio_t *io,unsigned mode) {
    int old_timeout=io->timeout;
    io->timeout=20000;
    gui_interrupted=0;
    void (*old_handler)(int)=signal(SIGINT,gui_sigint);
    puts("Starting Cyberpunk UI (PC clock and calendar over USB)...");
    fflush(stdout);
    mtk_echo8(io,0x80);
    gui_time_packet(io,(int)mode);
    if(!mtk_recv32(io)) {
        puts("LCD initialization failed. No GUI started.");
        goto done;
    }
    puts("OK opens menu. Back returns. Back at clock or Ctrl+C exits.");
    puts("External: green changes view; red returns to clock.");
    while(!gui_interrupted) {
        mtk_echo8(io,0x81);
        gui_time_packet(io,-1);
        unsigned result=mtk_recv32(io);
        if(result==1) break;
        usleep(100000);
    }
    mtk_echo8(io,0x82);
    mtk_recv32(io);
    puts("GUI closed.");
done:
    if(old_handler!=SIG_ERR) signal(SIGINT,old_handler);
    io->timeout=old_timeout;
}

static int mtk_handshake(usbio_t *io) {
	static const uint8_t handshake[] = { 0xa0, 0x0a, 0x50, 0x05 };
	int i, ret;

	for (i = 0; i < 4; i++) {
		usb_send(io, handshake + i, 1);
		ret = mtk_recv8(io) ^ handshake[i];
		if (ret != 0xff) {
			if (!ret && !i) {
				DBG_LOG("handshake already done\n");
				return 0;
			}
			ERR_EXIT("unexpected response\n");
		}
	}
	return 1;
}

static void mtk_send_long(usbio_t *io, const uint8_t *buf, size_t size) {
	uint32_t i, n, step = 1024;
	for (i = 0; i < size; i += n) {
		n = size - i;
		if (n > step) n = step;
		usb_send(io, buf + i, n);
	}
}

static uint8_t* loadfile(const char *fn, size_t *num) {
	size_t n, j = 0; uint8_t *buf = 0;
	FILE *fi = fopen(fn, "rb");
	if (fi) {
		fseek(fi, 0, SEEK_END);
		n = ftell(fi);
		if (n) {
			fseek(fi, 0, SEEK_SET);
			buf = (uint8_t*)malloc(n);
			if (buf) j = fread(buf, 1, n, fi);
		}
		fclose(fi);
	}
	if (num) *num = j;
	return buf;
}

static uint32_t mtk_checksum(const uint8_t *buf, uint32_t size) {
	uint32_t i, chk = 0;

	for (i = 0; i < (size & -2); i += 2)
		chk ^= buf[i] | buf[i + 1] << 8;

	if (size & 1) chk ^= buf[i];
	return chk;
}

static void mtk_send_da(usbio_t *io, const char *fn, uint32_t addr, uint32_t sig_len) {
	uint32_t chk1, chk2;
	uint8_t *mem; size_t size = 0;

	mem = loadfile(fn, &size);
	if (!mem) ERR_EXIT("loadfile(\"%s\") failed\n", fn);
	if (!size || size > 0x2000 || addr != 0x70008000 || sig_len != 0)
        ERR_EXIT("RAM payload must fit the original 8 KiB region\n");

	mtk_echo8(io, CMD_SEND_DA);
	mtk_echo32(io, addr);
	mtk_echo32(io, size);
	mtk_echo32(io, sig_len);
	mtk_status(io);

	chk2 = mtk_checksum(mem, size);
	mtk_send_long(io, mem, size);
	chk1 = mtk_recv16(io);
	free(mem);

	if (chk1 != chk2)
		ERR_EXIT("bad checksum (recv 0x%04x, calc 0x%04x)\n", chk1, chk2);
	mtk_status(io);
}

static uint64_t str_to_size(const char *str) {
	char *end; int shl = 0; uint64_t n;
	n = strtoull(str, &end, 0);
	if (*end) {
		if (!strcmp(end, "K")) shl = 10;
		else if (!strcmp(end, "M")) shl = 20;
		else if (!strcmp(end, "G")) shl = 30;
		else ERR_EXIT("unknown size suffix\n");
	}
	if (shl) {
		int64_t tmp = n;
		tmp >>= 63 - shl;
		if (tmp && ~tmp)
			ERR_EXIT("size overflow on multiply\n");
	}
	return n << shl;
}

#define REOPEN_FREQ 2

int main(int argc, char **argv) {
#if USE_LIBUSB
	libusb_device_handle *device;
#else
	int serial;
#endif
	usbio_t *io; int ret, i;
	int wait = 300 * REOPEN_FREQ;
	const char *tty = "/dev/ttyUSB0";
	int verbose = 0;
	int id_vendor = 0x0e8d, id_product = 0x0003;
	uint32_t info[4] = { -1, -1, -1, -1 };

#if USE_LIBUSB
	(void)tty;
	ret = libusb_init(NULL);
	if (ret < 0)
		ERR_EXIT("libusb_init failed: %s\n", libusb_error_name(ret));
#endif

	while (argc > 1) {
		if (!strcmp(argv[1], "--id")) {
			if (argc <= 2) ERR_EXIT("bad option\n");
			char *end;
			id_vendor = strtol(argv[2], &end, 16);
			if (end != argv[2] + 4 || !*end) ERR_EXIT("bad option\n");
			id_product = strtol(argv[2] + 5, &end, 16);
			if (end != argv[2] + 9) ERR_EXIT("bad option\n");
			argc -= 2; argv += 2;
		} else if (!strcmp(argv[1], "--tty")) {
			if (argc <= 2) ERR_EXIT("bad option\n");
			tty = argv[2];
			argc -= 2; argv += 2;
		} else if (!strcmp(argv[1], "--wait")) {
			if (argc <= 2) ERR_EXIT("bad option\n");
			wait = atoi(argv[2]) * REOPEN_FREQ;
			argc -= 2; argv += 2;
		} else if (!strcmp(argv[1], "--verbose")) {
			if (argc <= 2) ERR_EXIT("bad option\n");
			verbose = atoi(argv[2]);
			argc -= 2; argv += 2;
		} else if (argv[1][0] == '-') {
			ERR_EXIT("unknown option\n");
		} else break;
	}

	for (i = 0; ; i++) {
#if USE_LIBUSB
		device = libusb_open_device_with_vid_pid(NULL, id_vendor, id_product);
		if (device) break;
		if (i >= wait)
			ERR_EXIT("libusb_open_device failed\n");
#else
		(void)id_vendor; (void)id_product;
		serial = open(tty, O_RDWR | O_NOCTTY | O_SYNC);
		if (serial >= 0) break;
		if (i >= wait)
			ERR_EXIT("open(ttyUSB) failed\n");
#endif
		if (!i) DBG_LOG("Waiting for connection (%ds)\n", wait / REOPEN_FREQ);
		usleep(1000000 / REOPEN_FREQ);
	}

#if USE_LIBUSB
	io = usbio_init(device, 0);
#else
	io = usbio_init(serial, 0);
#endif
	io->verbose = verbose;

	while (argc > 1) {
		
		if (!strcmp(argv[1], "verbose")) {
			if (argc <= 2) ERR_EXIT("bad command\n");
			io->verbose = atoi(argv[2]);
			argc -= 2; argv += 2;

		} else if (!strcmp(argv[1], "bl_ver")) {
			uint8_t get_ver;

			get_ver = CMD_GET_BL_VER;
			usb_send(io, &get_ver, 1);
			mtk_recv8(io);
			if (io->buf[0] != get_ver)
				DBG_LOG("BOOTLOADER version: 0x%02x\n", io->buf[0]);
			argc -= 1; argv += 1;

		} else if (!strcmp(argv[1], "connect")) {
			uint8_t get_ver;
			uint32_t i, chip;

			mtk_handshake(io);

			get_ver = CMD_GET_VERSION;
			usb_send(io, &get_ver, 1);
			mtk_recv8(io);
			if (io->buf[0] != get_ver) {
				DBG_LOG("BROM version: 0x%02x\n", io->buf[0]);
				if (io->buf[0] < 5) ERR_EXIT("unexpected version\n");
			}

			get_ver = CMD_GET_BL_VER;
			usb_send(io, &get_ver, 1);
			mtk_recv8(io);
			if (io->buf[0] != get_ver)
				DBG_LOG("BOOTLOADER version: 0x%02x\n", io->buf[0]);

			for (i = 0; i < 4; i++) {
				mtk_echo8(io, CMD_LEGACY_READ);
				mtk_echo32(io, 0x80000000 + i * 4);
				mtk_echo32(io, 1);
				info[i] = mtk_recv16(io);
			}

			DBG_LOG("HW = %04X:%04X, SW = %04X:%04X\n",
					info[2], info[3], info[0], info[1]);

			chip = info[2];
			// disable watchdog
			

			DBG_LOG("CHIP ID: 0x%04X\n", chip);
			DBG_LOG("Watchdog unchanged\n");

			argc -= 1; argv += 1;

		
} else if (!strcmp(argv[1], "chiclama")) {

    char line[80];

    mtk_echo8(io, 0x60);

    unsigned magic = mtk_recv32(io);
    unsigned version = mtk_recv32(io);
    unsigned chip = mtk_recv32(io);
    unsigned subcode = mtk_recv32(io);

    if (magic != 0x43484c4d)
        ERR_EXIT("Invalid ChiclamaOS response\n");

    printf("\n");
    printf("==================================\n");
    printf("       CHICLAMA OS MOBILE\n");
    printf("==================================\n");
    printf("Version: 0.%u\n", version);
    printf("Chip: MT%04X\n", chip);
    printf("Subcode: %04X\n", subcode);
    printf("Boot: RAM\n");
    printf("Flash writes: DISABLED\n");
    if(version!=18)
        ERR_EXIT("This host requires matching ChiclamaOS 0.18 payload\n");
    mtk_echo8(io,0x84);
    unsigned compact=mtk_recv32(io);
    if(compact>=1) puts("Compact UI profile: legacy LCD bench commands omitted.");
    if(compact>=2) puts("Lean profile: RAM scratch test reduced to 128 bytes.");
    if(compact>=3) puts("Clock-first profile: SHA256 on device unavailable.");
    printf("Type help for commands.\n\n");

    if(argc>2 && !strcmp(argv[2],"gui")) {
        run_gui(io,0);
        argc--; argv++;
    }

    for (;;) {
        printf("chiclama> ");
        fflush(stdout);

        if (!fgets(line, sizeof(line), stdin))
            break;

        line[strcspn(line, "\r\n")] = 0;

        if (!strcmp(line, "exit"))
            break;

        else if (!strcmp(line, "help"))
            printf("gui | gui internal | gui external | note TEXT | info | status | ping | sha256 TEXT | crc32 TEXT | ramtest | selftest | keyinfo | keyon | keys | keyscan | lcdinfo | blinfo | lidscan | exit\n");

        else if (!strcmp(line, "info")) {
            mtk_echo8(io, 0x60);

            unsigned m = mtk_recv32(io);
            unsigned v = mtk_recv32(io);
            unsigned h = mtk_recv32(io);
            unsigned sub = mtk_recv32(io);

            printf("Magic: %08X\n", m);
            printf("Version: 0.%u\n", v);
            printf("Chip: MT%04X:%04X\n", h, sub);
        }

        else if (!strcmp(line, "ping")) {
            mtk_echo8(io, 0x61);
            printf("PONG %u\n",
                   (unsigned)mtk_recv32(io));
        }

        else if (!strcmp(line, "status")) {
            mtk_echo8(io, 0x62);

            printf("CLOCK: %08X\n",
                   (unsigned)mtk_recv32(io));

            printf("GATE:  %08X\n",
                   (unsigned)mtk_recv32(io));

            printf("LCD:   %08X\n",
                   (unsigned)mtk_recv32(io));

            printf("GPIO:  %08X\n",
                   (unsigned)mtk_recv32(io));
        }

        
        
        else if (!strcmp(line,"keyinfo")) {
            mtk_echo8(io,0x68);

            printf("KP_STA:  %04X\n",
                (unsigned)mtk_recv32(io));

            printf("DEBOUNCE: %04X\n",
                (unsigned)mtk_recv32(io));

            printf("TIMING:   %04X\n",
                (unsigned)mtk_recv32(io));

            printf("SELECT:   %04X\n",
                (unsigned)mtk_recv32(io));

            printf("ENABLE:   %04X\n",
                (unsigned)mtk_recv32(io));
        }

        else if (!strcmp(line,"keyon")) {
            mtk_echo8(io,0x69);

            printf("KP_ENABLE: %04X\n",
                (unsigned)mtk_recv32(io));
        }

        
else if (!strcmp(line,"gui") ||
         !strcmp(line,"gui internal") ||
         !strcmp(line,"gui external")) {
    run_gui(io,!strcmp(line,"gui internal")?1:
               !strcmp(line,"gui external")?2:0);
}
else if (!strcmp(line,"note") || !strncmp(line,"note ",5)) {
    const char *msg=line[4]?line+5:"";
    unsigned n=strlen(msg);
    if(n>48) {
        puts("Maximum note: 48 ASCII characters. RAM only.");
        continue;
    }
    uint8_t packet[49];
    packet[0]=(uint8_t)n;
    memcpy(packet+1,msg,n);
    mtk_echo8(io,0x83);
    usb_send(io,packet,n+1);
    puts(mtk_recv32(io)?"Note stored in RAM.":"Note rejected.");
}
else if (!strcmp(line,"keys")) {
            mtk_echo8(io,0x67);

            for(unsigned i=0;i<3;i++)
                printf("BANK %u: %08X\n",i,
                    (unsigned)mtk_recv32(io));
        }

        


else if(!strcmp(line,"blinfo")) {
    if(compact) { puts("Unavailable in compact profile."); continue; }
    mtk_echo8(io,0x72);

    for(unsigned i=0;i<12;i++)
        printf("%08X: %04X\n",
            0xa0700c00+i*4,
            (unsigned)mtk_recv32(io));

    printf("A0700C80: %04X\n",
        (unsigned)mtk_recv32(io));
}

else if(!strcmp(line,"lcdinfo")) {
    if(compact) { puts("Unavailable in compact profile."); continue; }

    mtk_echo8(io,0x6c);

    unsigned ok=mtk_recv32(io);
    printf("LCD initialization: %s\n",
        ok?"OK":"FAILED");

    for(unsigned i=0;i<3;i++)
        printf("LCD ID %u: %08X\n",
            i,(unsigned)mtk_recv32(io));

    for(unsigned i=0;i<4;i++)
        printf("LCD STATUS %u: %08X\n",
            i,(unsigned)mtk_recv32(io));

    printf("SERIAL: %08X\n",(unsigned)mtk_recv32(io));
    printf("CONTROL: %08X\n",(unsigned)mtk_recv32(io));

    for(unsigned i=0;i<3;i++)
        printf("ISINK %u: %04X\n",
            i,(unsigned)mtk_recv32(io));
}








else if (!strcmp(line,"lidscan")) {
    if(compact) { puts("Unavailable in compact profile."); continue; }
    uint32_t prev[2],now[2];

    printf("Open and close the phone slowly.\n");
    printf("Scanning GPIOs for about 20 seconds...\n");

    mtk_echo8(io,0x75);

    for(unsigned i=0;i<2;i++)
        prev[i]=mtk_recv32(io);

    printf("INITIAL: %08X %08X\n",
        (unsigned)prev[0],(unsigned)prev[1]);

    for(unsigned r=0;r<200;r++) {
        mtk_echo8(io,0x75);

        for(unsigned i=0;i<2;i++)
            now[i]=mtk_recv32(io);

        for(unsigned k=0;k<56;k++) {
            uint32_t bit=1u<<(k%32);

            if((now[k/32]^prev[k/32])&bit) {
                printf("GPIO %u: %u\n",k,
                    !!(now[k/32]&bit));
            }
        }

        prev[0]=now[0];
        prev[1]=now[1];

        fflush(stdout);
        usleep(100000);
    }

    printf("Scan complete.\n");
}










else if (!strcmp(line,"keyscan")) {
            uint32_t prev[3],now[3];

            unsigned events=0;

            printf("Press physical keys. Scanning...\n");

            mtk_echo8(io,0x67);

            for(unsigned i=0;i<3;i++)
                prev[i]=mtk_recv32(io);

            for(unsigned round=0;round<300;round++) {

                mtk_echo8(io,0x67);

                for(unsigned i=0;i<3;i++)
                    now[i]=mtk_recv32(io);

                for(unsigned k=0;k<75;k++) {
                    uint32_t bit=1u<<(k%32);

                    if((now[k/32]^prev[k/32])&bit) {
                        printf("KEY %u %s\n",k,
                            (now[k/32]&bit) ?
                            "UP":"DOWN");

                        events++;
                    }
                }

                for(unsigned i=0;i<3;i++)
                    prev[i]=now[i];

                fflush(stdout);
                usleep(100000);
            }

            printf("Scan complete. Events: %u\n",events);
        }

else if (!strcmp(line,"ramtest")) {
            mtk_echo8(io,0x66);

            unsigned bytes=mtk_recv32(io);
            unsigned errors=mtk_recv32(io);

            printf("RAM tested: %u bytes\n",bytes);
            printf("Errors: %u\n",errors);

            printf("%s\n",errors ?
                "RAMTEST FAILED":"RAMTEST PASSED");
        }

        else if (
            (!strncmp(line,"sha256",6) &&
            (line[6]==' ' || !line[6])) ||
            (!strncmp(line,"crc32",5) &&
            (line[5]==' ' || !line[5]))) {

            int sha=line[0]=='s';
            if(sha && compact>=3) {
                puts("SHA256 unavailable on device in clock-first profile.");
                continue;
            }
            const char *msg=line+(sha?6:5);

            if(*msg==' ') msg++;

            unsigned n=strlen(msg);

            if(n>55) {
                printf("Maximum: 55 bytes\n");
                continue;
            }

            uint8_t packet[56];

            packet[0]=n;
            memcpy(packet+1,msg,n);

            mtk_echo8(io,sha?0x65:0x64);
            usb_send(io,packet,n+1);

            if(sha) {
                unsigned status=mtk_recv32(io);

                if(status) {
                    printf("SHA256 error\n");
                    continue;
                }

                printf("SHA256: ");

                for(unsigned i=0;i<8;i++)
                    printf("%08x",
                        (unsigned)mtk_recv32(io));

                printf("\n");
            } else {
                printf("CRC32: %08X\n",
                    (unsigned)mtk_recv32(io));
            }
        }

else if (!strcmp(line, "selftest")) {
            uint8_t data[] = "123456789";

            mtk_echo8(io, 0x63);
            usb_send(io, data, 9);

            unsigned crc = mtk_recv32(io);

            printf("CRC32: %08X\n", crc);
            printf("%s\n",
                crc == 0xcbf43926u
                ? "SELFTEST PASSED"
                : "SELFTEST FAILED");
        }

        else if (line[0])
            printf("Unknown command. Type help.\n");
    }

    argc -= 1;
    argv += 1;

} else if (!strcmp(argv[1], "handshake")) {
			mtk_handshake(io);
			argc -= 1; argv += 1;

		} else if (!strcmp(argv[1], "simple_da")) {
			const char *fn; uint32_t addr;
			if (argc <= 3) ERR_EXIT("bad command\n");
			fn = argv[2];
			if(str_to_size(argv[3]) != 0x70008000u ||
               info[2]!=0x6261 || info[3]!=0x8000)
                ERR_EXIT("RAM-only launcher: expected MT6261:8000 at 0x70008000\n");
            addr=0x70008000;
            mtk_send_da(io, fn, addr, 0);

			mtk_echo8(io, CMD_JUMP_DA);
			mtk_echo32(io, addr);
			mtk_status(io);
			argc -= 3; argv += 3;

		} else {
			ERR_EXIT("unknown command\n");
		}
	}

	usbio_free(io);
#if USE_LIBUSB
	libusb_exit(NULL);
#endif
	return 0;
}
