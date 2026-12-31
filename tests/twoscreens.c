/* LD_PRELOAD for win98.sh: Xvfb has one screen, dwm is told about two side by side */
#include <X11/Xlibint.h>
#include <X11/extensions/Xinerama.h>

Bool
XineramaIsActive(Display *d)
{
	return True;
}

XineramaScreenInfo *
XineramaQueryScreens(Display *d, int *n)
{
	XineramaScreenInfo *s = Xmalloc(2 * sizeof *s);

	s[0] = (XineramaScreenInfo){ 0, 0, 0, 1600, 900 };
	s[1] = (XineramaScreenInfo){ 1, 1600, 0, 1000, 700 };
	*n = 2;
	return s;
}
