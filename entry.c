#include <stdint.h>
#include <stddef.h>
#include "ui_logic.h"
#include "clock_packet.h"

#ifndef CHICLAMA_PWM_THRESHOLD
#define CHICLAMA_PWM_THRESHOLD 620
#endif
#if CHICLAMA_PWM_THRESHOLD != 520 && CHICLAMA_PWM_THRESHOLD != 620
#error Unsupported backlight threshold
#endif

typedef struct {
	int (*set_baud)(unsigned baud);
	int unknown[3];
	uint32_t (*get_timer)(void);
	int (*check_timer)(uint32_t start, int delay);
	uint32_t (*timer_to_us)(uint32_t timer);
	uint32_t (*us_to_timer)(uint32_t delay_us);
	uint32_t (*timer_to_ms)(uint32_t timer);
	uint32_t (*ms_to_timer)(uint32_t delay_ms);
	uint32_t (*usleep)(uint32_t delay_us);
	uint32_t (*msleep)(uint32_t delay_ms);
} timer_t;

typedef struct {
	int unknown[4];
	int (*recv8)(void);
	int (*send8)(int val, int /* 1 */);
	int (*recv16)(void);
	int (*send16)(int val, int /* 1 */);
	int (*recv32)(void);
	int (*send32)(int val, int /* 1 */);
	int (*recv_buf)(void *buf, int size, int with_checksum);
	int (*send_buf)(void *buf, int size, int unused /* 0 */);
} usbio_t;

static inline uint32_t comm_check(volatile uint32_t *addr) {
	uint32_t a0 = addr[0], a1 = addr[1];
	// a0 = timer, a1 = usbio
	if ((a0 >> 16) == 0xfff0)
	if (a1 - a0 == sizeof(timer_t) && (uint32_t)addr - a1 == sizeof(usbio_t))
		return (uint32_t)a1;
	return 0;
}

static usbio_t *find_usbio(void) {
	volatile uint32_t *addr = (uint32_t*)0xfff00000;
	volatile uint32_t *end = addr + 0x10000 / 4;
	for (; addr < end; addr++) {
		uint32_t found = comm_check(addr);
		if (found)
			return (usbio_t*)found;
	}
	return NULL;
}

#define REG16(a) (*(volatile uint16_t *)(a))
#define REG32(a) (*(volatile uint32_t *)(a))


static uint32_t crc_byte(uint32_t crc,unsigned c) {
    crc^=c;
    for(unsigned j=0;j<8;j++)
        crc=(crc>>1)^(0xedb88320u&(0u-(crc&1u)));
    return crc;
}

#ifndef CHICLAMA_NO_SHA
static const uint32_t K[64] = {
0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,
0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,
0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,
0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,
0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,
0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,
0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,
0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,
0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2
};

static uint32_t rr(uint32_t x, unsigned n) {
    return (x>>n)|(x<<(32-n));
}

static void sha256_usb(usbio_t *io) {
    uint32_t w[64];

    unsigned n = (uint8_t)io->recv8();

    if(n>55) {
        for(unsigned i=0;i<n;i++)
            (void)io->recv8();

        io->send32(1,1);
        return;
    }

    for(unsigned i=0;i<16;i++) w[i]=0;

    for(unsigned i=0;i<n;i++)
        w[i>>2] |=
            (uint32_t)(uint8_t)io->recv8()
            << (24-8*(i&3));

    w[n>>2] |= 0x80u << (24-8*(n&3));

    w[15] = n*8;

    for(unsigned i=16;i<64;i++) {
        uint32_t x=w[i-15], y=w[i-2];

        w[i]=w[i-16]+
            (rr(x,7)^rr(x,18)^(x>>3))+
            w[i-7]+
            (rr(y,17)^rr(y,19)^(y>>10));
    }

    uint32_t a=0x6a09e667,b=0xbb67ae85;
    uint32_t c=0x3c6ef372,d=0xa54ff53a;
    uint32_t e=0x510e527f,f=0x9b05688c;
    uint32_t g=0x1f83d9ab,h=0x5be0cd19;

    for(unsigned i=0;i<64;i++) {
        uint32_t t1=h+
            (rr(e,6)^rr(e,11)^rr(e,25))+
            ((e&f)^((~e)&g))+K[i]+w[i];

        uint32_t t2=
            (rr(a,2)^rr(a,13)^rr(a,22))+
            ((a&b)^(a&c)^(b&c));

        h=g; g=f; f=e; e=d+t1;
        d=c; c=b; b=a; a=t1+t2;
    }

    io->send32(0,1);

    io->send32(a+0x6a09e667,1);
    io->send32(b+0xbb67ae85,1);
    io->send32(c+0x3c6ef372,1);
    io->send32(d+0xa54ff53a,1);
    io->send32(e+0x510e527f,1);
    io->send32(f+0x9b05688c,1);
    io->send32(g+0x1f83d9ab,1);
    io->send32(h+0x5be0cd19,1);
}

#endif

#ifdef CHICLAMA_LEAN
static volatile uint32_t scratch[32];
#else
static volatile uint32_t scratch[128];
#endif

static unsigned ramtest(void) {
    unsigned errors=0;

    static const uint32_t patterns[] = {
        0,0xffffffff,0xaaaaaaaa,0x55555555
    };

    for(unsigned p=0;p<4;p++) {
        for(unsigned i=0;i<sizeof(scratch)/sizeof(scratch[0]);i++)
            scratch[i]=patterns[p]^i;

        for(unsigned i=0;i<sizeof(scratch)/sizeof(scratch[0]);i++)
            if(scratch[i]!=(patterns[p]^i))
                errors++;
    }

    return errors;
}

static void ramtest_usb(usbio_t *io) {
    io->send32(sizeof(scratch),1);
    io->send32(ramtest(),1);
}

static uint32_t menu_prev[3];

static void keyboard_init(void) {
    REG16(0xa00d0024) &= ~1u;

    REG32(0xa0020c10) =
        (REG32(0xa0020c10) & ~0x77770000u)
        | 0x11110000u;

    REG32(0xa0020c20) =
        (REG32(0xa0020c20) & ~0x00777777u)
        | 0x00111111u;

    REG16(0xa00d0020) &= ~1u;
    REG16(0xa00d0024) |= 1u;
}

static void keyboard_read(uint32_t *v) {
    v[0]=(uint32_t)REG16(0xa00d0004) |
        ((uint32_t)REG16(0xa00d0008)<<16);

    v[1]=(uint32_t)REG16(0xa00d000c) |
        ((uint32_t)REG16(0xa00d0010)<<16);

    v[2]=REG16(0xa00d0014)&0x7ff;
}

static void menu_reset(void) {
    keyboard_read(menu_prev);
}

static unsigned key_tick(void) {
    uint32_t now[3];
    unsigned key=255;
    keyboard_read(now);
    for(unsigned k=0;k<75;k++) {
        uint32_t bit=1u<<(k%32);
        if((menu_prev[k/32] & ~now[k/32]) & bit) {
            key=k;
            break;
        }
    }
    for(unsigned i=0;i<3;i++) menu_prev[i]=now[i];
    return key;
}

#ifndef REG8
#define REG8(a) (*(volatile uint8_t *)(a))
#endif

static uint16_t lcd_id[3];
#ifndef CHICLAMA_COMPACT
static uint16_t lcd_status[4];
#endif

static unsigned lcd_ready;

typedef struct {
    uint32_t reserved[11];
    uint32_t (*msleep)(uint32_t);
} lcd_timer_t;

static void lcd_write(int ch, int data, uint8_t val) {
    uint32_t addr = ch == 1 ? 0xa0450f80 : 0xa0450fa0;
    addr += data ? 16 : 0;

    REG32(0xa0450028) &= ch == 1 ? ~7u : ~0xf00u;
    REG32(0xa0450028) = REG32(0xa0450028);

    if (ch == 1) {
        REG16(addr) = val;
    } else {
        REG32(0xa0020318) = 1u << 18;
        REG8(addr) = val;
        REG32(0xa0020314) = 1u << 18;
    }

    for (volatile unsigned i = 0; i < 200; i++);
}

static void hardware_setup(void) {
    (void)REG32(0xa0010300);
    REG32(0xa0010320) = 0xc1;
    (void)REG32(0xa0010300);

    (void)REG32(0xa0450028);

    /* Preservar clock original do BootROM */
    REG16(0xa0450018) &= ~0xc0c0u;

    REG32(0xa0450028) =
        (REG32(0xa0450028) & ~0xf17u) | 0x01000008u;

    REG32(0xa045001c) =
        (REG32(0xa045001c) & ~0x00ffffffu) | 0x00507700u;

    REG32(0xa0450020) =
        (REG32(0xa0450020) & ~0x00ff00ffu) | 0x00110010u;

    REG32(0xa0020810) =
        (REG32(0xa0020810) & ~0x700u) | 0x300u;

    
    (void)REG32(0xa0450028);

    (void)REG32(0xa0020c50);
    (void)REG32(0xa0020c60);

    REG32(0xa0020c50) =
        (REG32(0xa0020c50) & 0x000fffff) | 0x11100000;

    REG32(0xa0020c60) =
        (REG32(0xa0020c60) & ~0xffu) | 0x11;

    (void)REG32(0xa0020c50);
    (void)REG32(0xa0020c60);
    
}

static void probe_lcd(void) {
    uint32_t serial = REG32(0xa0450028);
    uint32_t ctrl = REG32(0xa045002c);

    REG32(0xa0450028) &= ~(1u << 24);
    REG32(0xa045002c) &= ~1u;

    lcd_write(1, 0, 0x04);

    REG32(0xa0450028) =
        (REG32(0xa0450028) & ~7u) | 1u;

    (void)REG16(0xa0450f90);

    REG32(0xa0450028) &= ~7u;
    REG32(0xa0450028) = REG32(0xa0450028);

    for (int i = 0; i < 3; i++)
        lcd_id[i] = REG16(0xa0450f90);

    REG32(0xa045002c) = ctrl;
    REG32(0xa0450028) = serial;
}

static void read_status(unsigned save) {
    uint32_t serial = REG32(0xa0450028);
    uint32_t ctrl = REG32(0xa045002c);

    REG32(0xa0450028) &= ~(1u << 24);
    REG32(0xa045002c) &= ~1u;

    lcd_write(1,0,0x09);

    REG32(0xa0450028) =
        (REG32(0xa0450028) & ~7u) | 1u;

    (void)REG16(0xa0450f90);

    REG32(0xa0450028) &= ~7u;
    REG32(0xa0450028) = REG32(0xa0450028);

    for(unsigned i=0; i<4; i++) {
        uint16_t value=REG16(0xa0450f90);
#ifndef CHICLAMA_COMPACT
        if(save) lcd_status[i]=value;
#else
        (void)value;
        (void)save;
#endif
    }

    REG32(0xa045002c) = ctrl;
    REG32(0xa0450028) = serial;
}

static void lcd_sequence(unsigned ch,lcd_timer_t *t,
                         const uint8_t *seq,unsigned len) {
    for(unsigned i=0;i<len;) {
        unsigned cmd=seq[i++],n=seq[i++];
        lcd_write(ch,0,cmd);
        while(n--) lcd_write(ch,1,seq[i++]);
        if(cmd==0x11) t->msleep(120);
        if(ch==2 && cmd==0x29) t->msleep(200);
    }
}

static unsigned lcd_init(usbio_t *io) {
    lcd_timer_t *t = (lcd_timer_t *)((uintptr_t)io - sizeof(lcd_timer_t));

    if (((uintptr_t)t->msleep & 0xffff0000u)
        != 0xfff00000u)
        return 0;
    

    static const uint8_t seq[] = {
        0xfe,0x00,
        0xef,0x00,
        0x36,0x01,0x48,
        0x3a,0x01,0x05,
        0xa4,0x02,0x44,0x44,
        0xa5,0x02,0x42,0x42,
        0xaa,0x02,0x88,0x88,
        0xae,0x01,0x2b,
        0xe8,0x02,0x11,0x00,
        0xe3,0x02,0x01,0x10,
        0xff,0x01,0x61,
        0xe9,0x01,0x08,
        0xac,0x01,0x00,
        0xad,0x01,0x33,
        0xaf,0x01,0x55,
        0xa6,0x02,0x2a,0x2a,
        0xa7,0x02,0x2b,0x2b,
        0xa8,0x02,0x18,0x18,
        0xa9,0x02,0x2a,0x2a,
        0x2a,0x04,0x00,0x00,0x00,0xef,
        0x2b,0x04,0x00,0x00,0x01,0x3f,
        0x2c,0x00,
        0xf0,0x06,0x02,0x00,0x00,0x00,0x00,0x02,
        0xf1,0x06,0x00,0x02,0x00,0x00,0x13,0x1b,
        0xf2,0x06,0x02,0x04,0x1d,0x05,0x05,0x2d,
        0xf3,0x06,0x1a,0x0d,0x59,0x03,0x03,0x69,
        0xf4,0x06,0x0e,0x19,0x17,0x00,0x04,0x0f,
        0xf5,0x06,0x04,0x11,0x12,0x36,0x36,0x00,
        0x11,0x00,
        0x29,0x00,
    };

    hardware_setup();

    REG16(0xa0450010) = 1;
    t->msleep(10);
    REG16(0xa0450010) = 0;
    t->msleep(20);
    REG16(0xa0450010) = 1;
    t->msleep(120);

    probe_lcd(); read_status(0);

    if ((lcd_id[0] & 255) != 0x93 ||
        (lcd_id[1] & 255) != 0x06) {
        return 0;
    }

    REG16(0xa0450010) = 1;
    t->msleep(10);
    REG16(0xa0450010) = 0;
    t->msleep(20);
    REG16(0xa0450010) = 1;
    t->msleep(120);

    lcd_sequence(1,t,seq,sizeof(seq));


    lcd_write(1,0,0x00);

    REG16(0xa0450018) |= 0x10u;
    REG16(0xa0450018) &= ~7u;
    REG16(0xa0450018) |= 1u;

    lcd_write(1,0,0xe9);
    lcd_write(1,1,0x08);
    lcd_write(1,0,0x00);
    lcd_write(1,0,0x29);

    t->msleep(120);
    read_status(1);

return 1;
}


static void oem_gpio50(void) {
    REG32(0xa0020c60) &= ~0xf00u;
    REG32(0xa0020314) = 1u << 18;
    REG32(0xa0020014) = 1u << 18;
}

static unsigned gui_ch;
static void gui_fill(unsigned x,unsigned y,unsigned w,unsigned h,uint16_t c);

static void oem_external(lcd_timer_t *t) {
    static const uint8_t seq[] = {
        0xfe,0x00,
        0xfe,0x00,
        0xef,0x00,
        0xb3,0x01,0x03,
        0x21,0x00,
        0x36,0x01,0xd8,
        0x3a,0x01,0x05,
        0xb4,0x01,0x21,
        0xb1,0x01,0xc0,
        0xe6,0x02,0x50,0x43,
        0xe7,0x02,0x56,0x43,
        0xf0,0x0e,0x0b,0x4d,0x1b,0x5e,0x8c,0x2c,0x2d,0x00,0x00,0x10,0x12,0x15,0x14,0x0f,
        0xf1,0x0e,0x01,0x28,0x2d,0x3a,0xb8,0x0d,0x0e,0x00,0x00,0x08,0x08,0x18,0x16,0x0f,
        0xfe,0x00,
        0xff,0x00,
        0x11,0x00,
        0x29,0x00,
    };

    lcd_sequence(2,t,seq,sizeof(seq));
}

static unsigned prepare_displays(usbio_t *io) {
    lcd_timer_t *t =
        (lcd_timer_t *)((uintptr_t)io-sizeof(lcd_timer_t));

    if (((uintptr_t)t->msleep & 0xffff0000u)
        != 0xfff00000u) {
        return 0;
    }

    oem_gpio50();

    lcd_ready = lcd_init(io);

    if (!lcd_ready) {
        return 0;
    }

    oem_gpio50();

    /* Etapa final identificada no firmware original. */
    lcd_write(1,0,0x2c);

    REG16(0xa0450018) =
        (REG16(0xa0450018) & ~7u) | 0x12u;

    lcd_write(1,0,0xe9);
    lcd_write(1,1,0x08);
    lcd_write(1,0,0x2c);
    lcd_write(1,0,0x29);

    t->msleep(120);

    /* Tela interna branca. */
    gui_ch=1; gui_fill(0,0,240,320,0xffff);

    /* Inicializacao independente da tela externa. */
    oem_external(t);

    /* Tela externa verde. */
    gui_ch=2; gui_fill(0,0,128,160,0x07e0);

    return 1;
}


static const uint8_t gui_font[][5] = {
{0x7e,0x11,0x11,0x11,0x7e},
{0x7f,0x49,0x49,0x49,0x36},
{0x3e,0x41,0x41,0x41,0x22},
{0x7f,0x41,0x41,0x22,0x1c},
{0x7f,0x49,0x49,0x49,0x41},
{0x7f,0x09,0x09,0x09,0x01},
{0x3e,0x41,0x49,0x49,0x7a},
{0x7f,0x08,0x08,0x08,0x7f},
{0x00,0x41,0x7f,0x41,0x00},
{0x20,0x40,0x41,0x3f,0x01},
{0x7f,0x08,0x14,0x22,0x41},
{0x7f,0x40,0x40,0x40,0x40},
{0x7f,0x02,0x0c,0x02,0x7f},
{0x7f,0x04,0x08,0x10,0x7f},
{0x3e,0x41,0x41,0x41,0x3e},
{0x7f,0x09,0x09,0x09,0x06},
{0x3e,0x41,0x51,0x21,0x5e},
{0x7f,0x09,0x19,0x29,0x46},
{0x46,0x49,0x49,0x49,0x31},
{0x01,0x01,0x7f,0x01,0x01},
{0x3f,0x40,0x40,0x40,0x3f},
{0x1f,0x20,0x40,0x20,0x1f},
{0x3f,0x40,0x38,0x40,0x3f},
{0x63,0x14,0x08,0x14,0x63},
{0x07,0x08,0x70,0x08,0x07},
{0x61,0x51,0x49,0x45,0x43},
{0x3e,0x51,0x49,0x45,0x3e},
{0x00,0x42,0x7f,0x40,0x00},
{0x42,0x61,0x51,0x49,0x46},
{0x21,0x41,0x45,0x4b,0x31},
{0x18,0x14,0x12,0x7f,0x10},
{0x27,0x45,0x45,0x45,0x39},
{0x3c,0x4a,0x49,0x49,0x30},
{0x01,0x71,0x09,0x05,0x03},
{0x36,0x49,0x49,0x49,0x36},
{0x06,0x49,0x49,0x29,0x1e},
{0x00,0x60,0x60,0x00,0x00},
{0,0,0,0,0},
{0,0x36,0x36,0,0}
};

#define BG 0x0843
#define CYAN 0x07ff
#define MAGENTA 0xf81f
#define WHITE 0xffff
#define ROW_BG 0x10a6

static ui_state ui;
static unsigned gui_active, gui_force;
static unsigned lid_candidate, lid_count;
static uint16_t gui_old[6];
static uint32_t ext_gpio_mode,ext_gpio_dir,ext_gpio_out;
static uint32_t serial_mode[2],control_mode[2];
static uint16_t lcd_mode[2];
static char clock_text[CLOCK_TIME_LEN+1],date_text[CLOCK_DATE_LEN+1];
static unsigned clock_weekday;
static char note[49];
static unsigned note_initialized;

static const char * const app_names[]={
    "NOTAS","MENSAGENS","CAMERA","CYBERSEC",
    "RADIO","CONEXOES","ARQUIVOS","SISTEMA"
};
static const char * const cyber_names[]={
    "HARDWARE","RAM TEST","CRC32","SHA256"
};

static void gui_window(unsigned x,unsigned y,
                       unsigned w,unsigned h) {
    unsigned ch=gui_ch;
    if(ch==2) { x+=2; y+=1; }
    unsigned xe=x+w-1,ye=y+h-1;
    lcd_write(ch,0,0x2a);
    lcd_write(ch,1,x>>8);
    lcd_write(ch,1,x&255);
    lcd_write(ch,1,xe>>8);
    lcd_write(ch,1,xe&255);
    lcd_write(ch,0,0x2b);
    lcd_write(ch,1,y>>8);
    lcd_write(ch,1,y&255);
    lcd_write(ch,1,ye>>8);
    lcd_write(ch,1,ye&255);
    lcd_write(ch,0,0x2c);
    if(ch==2) REG32(0xa0020318)=1u<<18;
}

static void gui_end_window(void) {
    if(gui_ch==2) REG32(0xa0020314)=1u<<18;
}

static volatile uint8_t *gui_port(void) {
    return (volatile uint8_t *)(uintptr_t)
        (gui_ch==1?0xa0450f90u:0xa0450fb0u);
}

static inline void gui_pixel(volatile uint8_t *p,uint16_t c) {
    *p=(uint8_t)(c>>8); *p=(uint8_t)c;
}

static void gui_fill(unsigned x,unsigned y,
                     unsigned w,unsigned h,uint16_t c) {
    gui_window(x,y,w,h);
    volatile uint8_t *p=gui_port();
    for(unsigned i=0;i<w*h;i++) gui_pixel(p,c);
    gui_end_window();
}

static void gui_text(unsigned x,unsigned y,
                     const char *str,unsigned scale,
                     uint16_t fg,uint16_t bg) {
    unsigned width=gui_ch==1?240:128;
    while(*str && x+6*scale<=width) {
        unsigned ch=(unsigned char)*str++,idx=37;
        if(ch>='a' && ch<='z') ch-=32;
        if(ch>='A' && ch<='Z') idx=ch-'A';
        else if(ch>='0' && ch<='9') idx=26+ch-'0';
        else if(ch=='.') idx=36;
        else if(ch==':') idx=38;
        gui_window(x,y,6*scale,8*scale);
        volatile uint8_t *p=gui_port();
        for(unsigned r=0;r<8;r++)
        for(unsigned sy=0;sy<scale;sy++)
        for(unsigned c=0;c<6;c++) {
            uint16_t color=bg;
            if(c<5 && (gui_font[idx][c]&(1u<<r))) color=fg;
            for(unsigned sx=0;sx<scale;sx++) gui_pixel(p,color);
        }
        gui_end_window();
        x+=6*scale;
    }
}

static void gui_backlight_on(void) {
    REG16(0xa0730010)=1;

    gui_old[0]=REG16(0xa0740018);
    gui_old[1]=REG16(0xa074001c);
    gui_old[2]=REG16(0xa0740020);
    gui_old[3]=REG16(0xa0700c10);
    gui_old[4]=REG16(0xa0700c20);
    gui_old[5]=REG16(0xa0700c14);

    REG16(0xa0740018)=gui_old[0]&~15u;
    REG16(0xa074001c)=649;
    REG16(0xa0740020)=CHICLAMA_PWM_THRESHOLD;

    REG16(0xa0700c14)=gui_old[5]|2u;
    REG16(0xa0700c10)=(gui_old[3]&~0x171u)|0x11;
    REG16(0xa0700c20)=(gui_old[4]&~0x171u)|0x11;
}

static void gui_backlight_off(void) {
    REG16(0xa0700c10)=gui_old[3];
    REG16(0xa0700c20)=gui_old[4];
    REG16(0xa0700c14)=gui_old[5];

    REG16(0xa0740020)=gui_old[2];
    REG16(0xa074001c)=gui_old[1];
    REG16(0xa0740018)=gui_old[0];
}

static void ext_light_on(void) {
    ext_gpio_mode=REG32(0xa0020c00);
    ext_gpio_dir=REG32(0xa0020000);
    ext_gpio_out=REG32(0xa0020300);
    REG32(0xa0020c00)=ext_gpio_mode&~0xf0u;
    REG32(0xa0020304)=2;
    REG32(0xa0020004)=2;
}

static void ext_light_off(void) {
    REG32(0xa0020008)=2;
    REG32((ext_gpio_out&2)?0xa0020304:0xa0020308)=2;
    if(ext_gpio_dir&2) REG32(0xa0020004)=2;
    REG32(0xa0020c00)=(REG32(0xa0020c00)&~0xf0u)
                    |(ext_gpio_mode&0xf0u);
}

static void gui_lights_off(void) {
    if(gui_ch==1) gui_backlight_off();
    else if(gui_ch==2) ext_light_off();
}

static void save_display(unsigned ch) {
    serial_mode[ch-1]=REG32(0xa0450028);
    control_mode[ch-1]=REG32(0xa045002c);
    lcd_mode[ch-1]=REG16(0xa0450018);
}

static void select_display(unsigned ch) {
    REG32(0xa0450028)=serial_mode[ch-1];
    REG32(0xa045002c)=control_mode[ch-1];
    REG16(0xa0450018)=lcd_mode[ch-1];
    gui_ch=ch;
}

static unsigned desired_display(void) {
    if(gui_force) return gui_force;
    return (REG32(0xa0020410)&(1u<<20))?1:2;
}

#ifndef CHICLAMA_NO_SHA
static unsigned gui_n,gui_input_n;
static uint32_t gui_result[9];

static int gui_capture(int val,int flag) {
    (void)flag;

    if(gui_n<9) gui_result[gui_n++]=val;
    return 0;
}

static int gui_input(void) {
    static const uint8_t v[]={3,'a','b','c'};

    return gui_input_n<4?
        v[gui_input_n++]:0;
}

#endif

static unsigned gui_selftest(unsigned action) {

    if(action==2) return ramtest()==0;

    if(action==3) {
        uint32_t crc=0xffffffffu;

        for(unsigned i=0;i<9;i++) crc=crc_byte(crc,'1'+i);

        return (crc^0xffffffffu)==0xcbf43926u;
    }

#ifndef CHICLAMA_NO_SHA
    if(action==4) {
        usbio_t fake;
        fake.send32=gui_capture;
        fake.recv8=gui_input;
        gui_n=0;
        gui_input_n=0;
        static const uint32_t expected[]={
            0,0xba7816bf,0x8f01cfea,
            0x414140de,0x5dae2223,
            0xb00361a3,0x96177a9c,
            0xb410ff61,0xf20015ad
        };

        sha256_usb(&fake);

        if(gui_n!=9) return 0;

        for(unsigned i=0;i<9;i++)
            if(gui_result[i]!=expected[i])
                return 0;

        return 1;
    }

#else
    if(action==4) return 0;
#endif
    return REG16(0x80000008)==0x6261;
}

#include "clock_ui.h"

static void gui_header(const char *title) {
    gui_text(12,10,title,2,CYAN,BG);
    gui_fill(12,35,216,2,MAGENTA);
}

static void gui_items(unsigned cyber) {
    unsigned count=cyber?CYBER_COUNT:MENU_COUNT;
    unsigned selected=cyber?ui.cyber:ui.selected;
    const char * const *names=cyber?cyber_names:app_names;
    gui_header(cyber?"CYBERSEC":"CHICLAMA OS");
    for(unsigned i=0;i<count;i++) {
        unsigned y=44+i*30;
        uint16_t bg=i==selected?CYAN:ROW_BG;
        gui_fill(12,y,216,25,bg);
        gui_text(20,y+5,names[i],2,i==selected?BG:WHITE,bg);
    }
    gui_text(12,301,"OK SELECT   BACK",1,MAGENTA,BG);
}

static void gui_render(void) {
    if(gui_ch==2) {
        gui_fill(0,0,128,160,BG);
        if(!ui.external) {gui_clock_frame();gui_clock();}
        else {
            gui_text(4,12,"CHICLAMA",2,CYAN,BG);
            gui_fill(4,35,120,2,MAGENTA);
            if(ui.external==1) {
                gui_text(4,60,"MT6261",2,WHITE,BG);
                gui_text(4,88,"RAM BOOT",2,CYAN,BG);
            } else {
                gui_text(4,60,"CRC32",2,WHITE,BG);
                gui_text(4,88,gui_selftest(3)?"PASS":"FAIL",2,CYAN,BG);
            }
            gui_text(4,146,"GREEN NEXT RED BACK",1,MAGENTA,BG);
        }
        return;
    }
    gui_fill(0,0,240,320,BG);
    if(ui.page==HOME) {gui_clock_frame();gui_clock();}
    else if(ui.page==MENU || ui.page==CYBER) gui_items(ui.page==CYBER);
    else if(ui.page==RESULT) {
        gui_header(cyber_names[ui.cyber]);
#ifdef CHICLAMA_NO_SHA
        if(ui.cyber==3) {
            gui_text(18,105,"INDISPONIVEL",2,MAGENTA,BG);
        } else
#endif
        {
            unsigned ok=gui_selftest(ui.cyber+1);
            gui_text(18,105,ok?"PASS":"FAIL",4,ok?CYAN:MAGENTA,BG);
        }
        gui_text(18,190,"OK BACK",2,WHITE,BG);
    } else {
        gui_header(app_names[ui.selected]);
        if(ui.selected==0) {
            char line[17];
            if(!note_initialized || !note[0])
                gui_text(18,65,"NOTA VIA USB",2,WHITE,BG);
            else for(unsigned r=0;r<3;r++) {
                unsigned n=0;
                if(r && !note[r*16-1]) break;
                while(n<16 && note[r*16+n]) {
                    line[n]=note[r*16+n]; n++;
                }
                line[n]=0;
                gui_text(18,65+r*24,line,2,WHITE,BG);
                if(n<16) break;
            }
            gui_text(18,260,"RAM ONLY",1,MAGENTA,BG);
        } else if(ui.selected==7) {
            gui_text(18,65,"MT6261",2,WHITE,BG);
            gui_text(18,93,"VERSION 0.18",2,CYAN,BG);
            gui_text(18,121,"RAM BOOT",2,WHITE,BG);
            gui_text(18,149,"FLASH OFF",2,WHITE,BG);
        } else {
            gui_text(18,65,"DRIVER PENDENTE",2,MAGENTA,BG);
        }
        gui_text(18,301,"OK BACK",1,CYAN,BG);
    }
}

static unsigned read_clock(usbio_t *io) {
    unsigned changed=0;
    for(unsigned i=0;i<CLOCK_TIME_LEN+CLOCK_DATE_LEN;i++) {
        unsigned c=(uint8_t)io->recv8();
        char *dst=i<CLOCK_TIME_LEN?clock_text+i:date_text+i-CLOCK_TIME_LEN;
        if(i==2) c=':';
        else if(i==7 || i==10) c='.';
        else if(c<'0'||c>'9') c='0';
        if(*dst!=(char)c) changed=1;
        *dst=(char)c;
    }
    clock_text[CLOCK_TIME_LEN]=0;
    date_text[CLOCK_DATE_LEN]=0;
    unsigned day=(uint8_t)io->recv8();
    if(day>6) day=0;
    if(day!=clock_weekday) changed=1;
    clock_weekday=day;
    return changed;
}

static void gui_switch(unsigned ch) {
    gui_lights_off();
    select_display(ch);
    ui_reset(&ui);
    menu_reset();
    gui_render();
    if(ch==1) gui_backlight_on();
    else ext_light_on();
}

static unsigned gui_start(usbio_t *io) {
    gui_ch=0; gui_active=0;
    gui_force=(uint8_t)io->recv8();
    if(gui_force>2) gui_force=0;
    read_clock(io);
    if(!prepare_displays(io)) return 0;
    save_display(2);
    lcd_write(1,0,0xfe);
    lcd_write(1,0,0xef);
    lcd_write(1,0,0xe9);
    lcd_write(1,1,0);
    REG32(0xa0450028)&=~(1u<<24);
    REG32(0xa045002c)&=~1u;
    REG16(0xa0450018)=(REG16(0xa0450018)&~7u)|0x12u;
    save_display(1);
    gui_ch=0;
    keyboard_init();
    lid_count=0;
    lid_candidate=desired_display();
    gui_switch(lid_candidate);
    gui_active=1;
    return 1;
}

static void gui_stop(void) {
    if(gui_active) gui_lights_off();
    gui_ch=0; gui_active=0;
}

static unsigned gui_poll(usbio_t *io) {
    unsigned changed=read_clock(io);
    if(!gui_active) return 0;
    unsigned ch=desired_display();
    if(ch!=lid_candidate) {lid_candidate=ch;lid_count=0;}
    else if(ch!=gui_ch && ++lid_count>=2) {
        gui_switch(ch); lid_count=0; return 2;
    }
    unsigned action=ui_key(&ui,key_tick(),gui_ch);
    if(action==EXIT_GUI) {gui_stop();return 1;}
    if(action==REDRAW) {gui_render();return 2;}
    if(changed && ((gui_ch==1 && ui.page==HOME) ||
                   (gui_ch==2 && !ui.external))) gui_clock();
    return 0;
}

uint32_t entry_main(uint32_t arg0, uint32_t arg1,
    uint32_t arg2, uint32_t arg3,
    uint32_t arg4, uint32_t arg5) {

    usbio_t *io = find_usbio();

    uint32_t counter = 0;

    
    if (!io) for (;;);

    if (REG16(0x80000008) == 0x6261) {
        REG16(0xa0030000) = 0x2200;
    }


    lcd_ready=0;
    gui_active=0; gui_ch=0; note_initialized=0; note[0]=0;
    for(unsigned i=0;i<sizeof(clock_text);i++) clock_text[i]=0;
    for(unsigned i=0;i<sizeof(date_text);i++) date_text[i]=0;
    clock_weekday=0;
    keyboard_init();
    menu_reset();

    for (;;) {
        unsigned cmd = io->recv8();

        io->send8(cmd, 1);

        switch (cmd) {
case 0x80:
    if(gui_active) gui_stop();
    io->send32(gui_start(io),1);
    break;

case 0x81:
    io->send32(gui_poll(io),1);
    break;

case 0x82:
    gui_stop();
    io->send32(1,1);
    break;

case 0x84:
#if defined(CHICLAMA_NO_SHA)
    io->send32(3,1);
#elif defined(CHICLAMA_LEAN)
    io->send32(2,1);
#elif defined(CHICLAMA_COMPACT)
    io->send32(1,1);
#else
    io->send32(0,1);
#endif
    break;

case 0x83: {
    unsigned n=(uint8_t)io->recv8();
    for(unsigned i=0;i<n;i++) {
        unsigned c=(uint8_t)io->recv8();
        if(i<48) note[i]=c>=32 && c<=126?(char)c:' ';
    }
    note[n<48?n:48]=0;
    note_initialized=1;
    io->send32(n<=48,1);
    break;
}

        case 0x60:
            io->send32(0x43484c4d, 1);
            io->send32(18,1);
            io->send32(REG16(0x80000008), 1);
            io->send32(REG16(0x8000000c), 1);
            break;

        case 0x61:
            io->send32(++counter, 1);
            break;

        case 0x62:
            io->send32(REG32(0xa001011c), 1);
            io->send32(REG32(0xa0010300), 1);
            io->send32(REG32(0xa0450028), 1);
            io->send32(REG32(0xa0020c60), 1);
            break;

        
        case 0x64: {
            unsigned n=(uint8_t)io->recv8();
            uint32_t crc=0xffffffffu;

            for(unsigned i=0;i<n;i++) crc=crc_byte(crc,(uint8_t)io->recv8());

            io->send32(crc^0xffffffffu,1);
            break;
        }

#ifndef CHICLAMA_NO_SHA
        case 0x65:
            sha256_usb(io);
            break;
#endif

        
        case 0x67: {
            uint32_t banks[3];
            keyboard_read(banks);
            for(unsigned i=0;i<3;i++) io->send32(banks[i],1);
            break;
        }

        case 0x68:
            io->send32(REG16(0xa00d0000),1);
            io->send32(REG16(0xa00d0018),1);
            io->send32(REG16(0xa00d001c),1);
            io->send32(REG16(0xa00d0020),1);
            io->send32(REG16(0xa00d0024),1);
            break;

        

case 0x69:
    keyboard_init();
    io->send32(REG16(0xa00d0024),1);
    break;


#ifndef CHICLAMA_COMPACT
case 0x6c:
    for(unsigned i=0;i<3;i++) lcd_id[i]=0;
    for(unsigned i=0;i<4;i++) lcd_status[i]=0;

    lcd_ready=lcd_init(io);

    io->send32(lcd_ready,1);

    for(unsigned i=0;i<3;i++)
        io->send32(lcd_id[i],1);

    for(unsigned i=0;i<4;i++)
        io->send32(lcd_status[i],1);

    io->send32(REG32(0xa0450028),1);
    io->send32(REG32(0xa045002c),1);

    for(unsigned i=0;i<3;i++)
        io->send32(REG16(0xa0700c00+i*16),1);

    break;

case 0x75:
    io->send32(REG32(0xa0020400),1);
    io->send32(REG32(0xa0020410),1);
    break;



case 0x72:
    for(unsigned i=0;i<12;i++)
        io->send32(REG16(0xa0700c00+i*4),1);

    io->send32(REG16(0xa0700c80),1);
    break;

#endif
case 0x66:
            ramtest_usb(io);
            break;

case 0x63: {
            uint32_t crc = 0xffffffffu;

            for(unsigned i=0;i<9;i++)
                crc=crc_byte(crc,(uint8_t)io->recv8());

            io->send32(crc ^ 0xffffffffu, 1);
            break;
        }
        }
    }
}
