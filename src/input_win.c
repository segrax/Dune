#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <mmsystem.h>
#include "input_win.h"
#include "init.h"
#include "cursor.h"
#include "joystick.h"
#include "pointer.h"
#include "hud.h"
#include "play.h"
#include "world.h"
#include "dispatch.h"
#include "map_zoom_win.h"
#include <string.h>

static Joystick stick;
static JoystickInput previous;
static unsigned stick_buttons; /* 1DD95: bits 4 and 5 of the preceding sample. */
static ULONGLONG retry;
static int active, sending;

/* 1E62B NOM disables physical mouse input only. The keyboard and
   joystick deliver synthetic mouse events through the same window. */
int input_ignore_mouse(UINT message)
{
    return (launch_options.system&64) && !sending &&
           message>=WM_MOUSEFIRST && message<=WM_MOUSELAST;
}

int input_position(HWND window, RECT view, int *x, int *y)
{
    if (IsRectEmpty(&view)) return 0;
    if (active) {
        *x=runtime.pointer_x;
        *y=runtime.pointer_y;
        return 1;
    }
    if (launch_options.system&64) return 0;
    POINT p;
    if (!GetCursorPos(&p) || !ScreenToClient(window,&p) || !PtInRect(&view,p)) return 0;
    *x=(p.x-view.left)*320/(view.right-view.left);
    *y=(p.y-view.top)*200/(view.bottom-view.top);
    map_zoom_point(view,p,x,y);                         /* Port: enhancement */
    return 1;
}

/* Port: enhancement. A message point_event or sync_fire sends at the
   keys' pointer, whose point is the 1x picture's already. */
int input_keys_message(void)
{
    return sending && active;
}

/* The keys take over the pointer where the driver left it (DC36/DC38). */
static void activate(void)
{
    active=1;
}

static void point_event(HWND window, RECT view, int click)
{
    int x=view.left+(2*runtime.pointer_x+1)*(view.right-view.left)/640;
    int y=view.top+(2*runtime.pointer_y+1)*(view.bottom-view.top)/400;
    LPARAM point=MAKELPARAM(x,y);
    ++sending;
    SendMessageA(window,WM_MOUSEMOVE,0,point);
    if (click) {
        SendMessageA(window,WM_LBUTTONDOWN,MK_LBUTTON,point);
        SendMessageA(window,WM_LBUTTONUP,0,point);
    }
    --sending;
}

/* The keypad keys (make codes 47h..53h, the grey keys among them) are
   1DF56's: input_keyboard holds them in CEC8 and the polls move the
   pointer. Here they only take the pointer from the mouse; the mouse
   takes it back. */
int input_message(HWND window, RECT view, UINT message, WPARAM key, LPARAM param)
{
    (void)window;
    (void)view;
    if (sending) return 0;
    if (message==WM_KILLFOCUS || message==WM_MOUSEMOVE ||
        message==WM_LBUTTONDOWN || message==WM_RBUTTONDOWN) {
        active=0;
        runtime.glide.remaining=0;
        return 0;
    }
    if (message!=WM_KEYDOWN && message!=WM_KEYUP) return 0;
    unsigned scan=(unsigned)(param>>16)&255;
    if ((key<VK_NUMPAD0 || key>VK_NUMPAD9) && (scan<0x47 || scan>0x53)) return 0;
    if (message==WM_KEYDOWN) activate();
    return 1;
}

/* Port: a keypad key is held for 1DF56. */
int input_pointer_keys(void)
{
    for (int i=0;i<13;++i)
        if (runtime.keypad[i]) return 1;
    return 0;
}

/* 1DF79 ORs the key states of scan codes 39h (Space, CEBA), 1Ch (Enter,
   CE9D) and E0h 1Ch (keypad Enter, CEE6) into the left button bit at
   DC34h. Holding either key holds the button at the pointer, whatever
   the game is showing; 1171A and 1D92B clear the keys. The window gets a
   button message without MK_LBUTTON: game_event_loop reads the keys
   itself, the other screens take the message as the click. */
static unsigned pressed;

static void sync_fire(HWND window, RECT view)
{
    unsigned now=runtime.space_key|runtime.enter_key|runtime.keypad_enter;
    if (!now==!pressed) return;
    pressed=now;
    LPARAM point;
    if (launch_options.system&64) activate();
    if (active) {
        point=MAKELPARAM(view.left+(2*runtime.pointer_x+1)*(view.right-view.left)/640,
                         view.top+(2*runtime.pointer_y+1)*(view.bottom-view.top)/400);
    } else {
        POINT p={0,0};
        GetCursorPos(&p);
        ScreenToClient(window,&p);
        point=MAKELPARAM(p.x,p.y);
    }
    ++sending;
    if (now) SendMessageA(window,WM_LBUTTONDOWN,0,point);
    else SendMessageA(window,WM_LBUTTONUP,0,point);
    --sending;
}

/* IRQ 1 (1EFE7): the key table CE81, FFh while the key of each make code
   below 5Ah is held, and CEE8, the make code of the last key. The E0h
   prefix is dropped, so the grey keys are the keypad's and keypad Enter
   is Enter. F2 (Port: enhancement) and F11 are the window's. */
void input_keyboard(UINT message, WPARAM key, LPARAM param)
{
    if (message==WM_KILLFOCUS) {
        runtime.ctrl_key=runtime.pause_key=runtime.space_key=runtime.enter_key=0;
        memset(runtime.keypad,0,sizeof runtime.keypad);
        return;
    }
    if (message!=WM_KEYDOWN && message!=WM_KEYUP) return;
    if (key==VK_F11 || key==VK_F2) return;            /* Port: enhancement, F2 */
    unsigned scan=(unsigned)(param>>16)&0xff;
    if (!scan) scan=MapVirtualKeyA((UINT)key,MAPVK_VK_TO_VSC);
    uint8_t held=message==WM_KEYDOWN ? 0xff : 0;
    if (scan==0x1d) runtime.ctrl_key=held;             /* CE9E */
    else if (scan==0x19) runtime.pause_key=held;       /* CE9A */
    else if (scan==0x39) runtime.space_key=held;       /* CEBA */
    else if (scan==0x1c) runtime.enter_key=held;       /* CE9D */
    else if (scan>=0x47 && scan<=0x53) runtime.keypad[scan-0x47]=held; /* CEC8 */
    if (held && scan<0x5a) runtime.scan_code=(uint8_t)scan; /* 1F012 */
}

/* The fire keys input_keyboard holds become the window's button. */
int input_fire(HWND window, RECT view, UINT message, WPARAM key, LPARAM param)
{
    (void)param;
    if (message==WM_KILLFOCUS) {
        sync_fire(window,view);
        return 0;
    }
    if (message!=WM_KEYDOWN && message!=WM_KEYUP) return 0;
    if (key!=VK_SPACE && key!=VK_RETURN) return 0;
    sync_fire(window,view);
    return 1;
}

static JoystickInput read_stick(void)
{
    ULONGLONG now=GetTickCount64();
    JOYINFOEX info={0};
    info.dwSize=sizeof info;
    info.dwFlags=JOY_RETURNX|JOY_RETURNY|JOY_RETURNBUTTONS;
    if (now<retry) return (JoystickInput){0};
    if (joyGetPosEx(JOYSTICKID1,&info)!=JOYERR_NOERROR) {
        retry=now+2000;
        stick=(Joystick){0};
        stick_buttons=0;
        return (JoystickInput){0};
    }
    stick_buttons=(info.dwButtons&3)<<4;
    uint16_t x=(uint16_t)(info.dwXpos>>6), y=(uint16_t)(info.dwYpos>>6);
    if ((launch_options.system&128) && !stick.left && !stick.right && !stick.up && !stick.down) {
        const uint16_t *j=launch_options.joystick;
        stick=(Joystick){j[0],j[1],j[2],j[3]};            /* 39AB */
    }
    if (!calibrate_joystick(&stick,x,y)) return (JoystickInput){0};
    return poll_joystick(&stick,x,y,stick_buttons);
}

/* 1DD91..1DD9C. A second button can skip even with the first held. */
int input_stick_press(void)
{
    unsigned prior=stick_buttons;
    previous=read_stick();
    return (stick_buttons&~prior&0x30)!=0;
}

/* 1DF53 1DD10: the joystick aims as a keypad key would. */
void input_poll(HWND window, RECT view, unsigned tick)
{
    (void)tick;
    if (GetForegroundWindow()!=window || IsRectEmpty(&view)) return;
    sync_fire(window,view);
    JoystickInput keys=read_stick();
    int fire=keys.fire && !previous.fire;
    previous=keys;
    int dx=!!keys.right-!!keys.left, dy=!!keys.down-!!keys.up;
    if (!runtime.glide.remaining && (dx || dy)) {
        activate();
        aim_pointer(dx,dy);
    }
    if (fire) {
        activate();
        point_event(window,view,1);
    }
}
