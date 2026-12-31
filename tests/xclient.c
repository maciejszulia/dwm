/* test client for win98.sh
 *   xclient dialog PARENT TITLE   a 300x120 window, transient for PARENT, that is dragged
 *                                 by its inside like a client with its own title bar
 *   xclient drag WINDOW           asks for such a drag with no button held */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>

/* what a client with its own title bar sends when that is pressed */
static void
handover(Display *d, Window root, Window w)
{
	XEvent e = {0};
	Window r;
	int x, y, i;
	unsigned int m;

	XUngrabPointer(d, CurrentTime);
	XQueryPointer(d, root, &r, &r, &x, &y, &i, &i, &m);
	e.xclient.type = ClientMessage;
	e.xclient.window = w;
	e.xclient.message_type = XInternAtom(d, "_NET_WM_MOVERESIZE", False);
	e.xclient.format = 32;
	e.xclient.data.l[0] = x;
	e.xclient.data.l[1] = y;
	e.xclient.data.l[2] = 8;
	e.xclient.data.l[3] = 1;
	XSendEvent(d, root, False, SubstructureRedirectMask|SubstructureNotifyMask, &e);
	XFlush(d);
}

int
main(int argc, char *argv[])
{
	Display *d = XOpenDisplay(NULL);
	Window w, root;
	XEvent e;

	if (!d || argc < 3)
		return 1;
	root = DefaultRootWindow(d);
	w = strtoul(argv[2], NULL, 0);
	if (!strcmp(argv[1], "drag")) {
		handover(d, root, w);
		XCloseDisplay(d);
		return 0;
	}
	if (argc < 4)
		return 1;
	w = XCreateSimpleWindow(d, root, 0, 0, 300, 120, 0, 0, 0x808080);
	XSetTransientForHint(d, w, strtoul(argv[2], NULL, 0));
	XStoreName(d, w, argv[3]);
	XSelectInput(d, w, ButtonPressMask);
	XMapWindow(d, w);
	while (!XNextEvent(d, &e))
		if (e.type == ButtonPress)
			handover(d, root, w);
	return 0;
}
