#ifndef DUNE_INPUT_WIN_H
#define DUNE_INPUT_WIN_H

/* Windows messages use client pixels. The software pointer lives in
   game coordinates so moving it never warps the desktop cursor. */
int input_ignore_mouse(UINT message);
int input_position(HWND window, RECT view, int *x, int *y);
int input_message(HWND window, RECT view, UINT message, WPARAM key, LPARAM param);
void input_keyboard(UINT message, WPARAM key, LPARAM param);
int input_fire(HWND window, RECT view, UINT message, WPARAM key, LPARAM param);
int input_stick_press(void);
void input_poll(HWND window, RECT view, unsigned tick);
int input_pointer_keys(void);
int input_keys_message(void);   /* Port: enhancement, map_zoom_win.c */
#endif
