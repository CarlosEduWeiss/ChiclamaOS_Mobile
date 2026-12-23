#include <assert.h>
#include <stdio.h>
#include "ui_logic.h"
int main(void) {
    ui_state s;
    ui_reset(&s);
    assert(s.page==HOME && s.external==0);
    assert(ui_key(&s,52,1)==NO_CHANGE);
    assert(ui_key(&s,64,1)==REDRAW && s.page==MENU);
    assert(ui_key(&s,4,1)==REDRAW && s.selected==MENU_COUNT-1);
    assert(ui_key(&s,19,1)==REDRAW && s.selected==0);
    for(unsigned i=0;i<3;i++) ui_key(&s,19,1);
    assert(s.selected==3);
    assert(ui_key(&s,36,1)==REDRAW && s.page==CYBER);
    assert(ui_key(&s,4,1)==REDRAW && s.cyber==CYBER_COUNT-1);
    assert(ui_key(&s,64,1)==REDRAW && s.page==RESULT);
    assert(ui_key(&s,51,1)==REDRAW && s.page==CYBER);
    assert(ui_key(&s,51,1)==REDRAW && s.page==MENU);
    assert(ui_key(&s,51,1)==REDRAW && s.page==HOME);
    assert(ui_key(&s,51,1)==EXIT_GUI);
    ui_reset(&s);
    assert(ui_key(&s,52,2)==REDRAW && s.external==1);
    assert(ui_key(&s,52,2)==REDRAW && s.external==2);
    assert(ui_key(&s,67,2)==REDRAW && s.external==0);
    assert(ui_key(&s,67,2)==NO_CHANGE);
    assert(ui_key(&s,64,2)==NO_CHANGE);
    assert(ui_key(&s,52,2)==REDRAW);
    assert(ui_key(&s,52,2)==REDRAW);
    assert(ui_key(&s,52,2)==REDRAW && s.external==0);
    puts("PASS: clock / menus / arrow wrap / external buttons / exit");
}
