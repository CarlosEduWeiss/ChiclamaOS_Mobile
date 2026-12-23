#ifndef CHICLAMA_UI_LOGIC_H
#define CHICLAMA_UI_LOGIC_H

enum { HOME, MENU, CYBER, APP, RESULT };
enum { MENU_COUNT=8, CYBER_COUNT=4 };
enum { NO_CHANGE, REDRAW, EXIT_GUI };

typedef struct {
    unsigned char page, selected, cyber, external;
} ui_state;

static void ui_reset(ui_state *s) {
    s->page=HOME; s->selected=0; s->cyber=0; s->external=0;
}

static unsigned ui_key(ui_state *s,unsigned key,unsigned screen) {
    if(screen==2) {
        if(key==52) {
            s->external++;
            if(s->external==3) s->external=0;
            return REDRAW;
        }
        if(key==67 && s->external) {
            s->external=0;
            return REDRAW;
        }
        return NO_CHANGE;
    }
    if(key==51) {
        if(s->page==HOME) return EXIT_GUI;
        if(s->page==RESULT) s->page=CYBER;
        else if(s->page==APP || s->page==CYBER) s->page=MENU;
        else s->page=HOME;
        return REDRAW;
    }
    if(s->page==MENU || s->page==CYBER) {
        unsigned char *sel=s->page==MENU?&s->selected:&s->cyber;
        unsigned count=s->page==MENU?MENU_COUNT:CYBER_COUNT;
        if(key==4 || key==34 || key==49) {
            *sel=*sel?(unsigned)*sel-1u:count-1u;
            return REDRAW;
        }
        if(key==19) {
            if(++*sel==count) *sel=0;
            return REDRAW;
        }
    }
    if(key==36 || key==64) {
        if(s->page==HOME) s->page=MENU;
        else if(s->page==MENU) s->page=s->selected==3?CYBER:APP;
        else if(s->page==CYBER) s->page=RESULT;
        else if(s->page==RESULT) s->page=CYBER;
        else s->page=MENU;
        return REDRAW;
    }
    return NO_CHANGE;
}
#endif
