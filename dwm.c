/* See LICENSE file for copyright and license details.
 *
 * dynamic window manager is designed like any other X client as well. It is
 * driven through handling X events. In contrast to other X clients, a window
 * manager selects for SubstructureRedirectMask on the root window, to receive
 * events about window (dis-)appearance. Only one X connection at a time is
 * allowed to select for this event mask.
 *
 * The event handlers of dwm are organized in an array which is accessed
 * whenever a new event has been fetched. This allows event dispatching
 * in O(1) time.
 *
 * Each child of the root window is called a client, except windows which have
 * set the override_redirect flag. Clients are organized in a linked client
 * list on each monitor, the focus history is remembered through a stack list
 * on each monitor. Each client contains a bit array to indicate the tags of a
 * client.
 *
 * Keys and tagging rules are organized as arrays and defined in config.h.
 *
 * To understand everything else, start reading main().
 */
#include <errno.h>
#include <locale.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <X11/cursorfont.h>
#include <X11/keysym.h>
#include <X11/XF86keysym.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xproto.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xfixes.h>
#include <X11/extensions/XInput2.h>
#ifdef XINERAMA
#include <X11/extensions/Xinerama.h>
#endif /* XINERAMA */
#include <X11/Xft/Xft.h>

#include "drw.h"
#include "util.h"

/* macros */
#define BUTTONMASK              (ButtonPressMask|ButtonReleaseMask)
#define CLEANMASK(mask)         (mask & ~(numlockmask|LockMask) & (ShiftMask|ControlMask|Mod1Mask|Mod2Mask|Mod3Mask|Mod4Mask|Mod5Mask))
#define INTERSECT(x,y,w,h,m)    (MAX(0, MIN((x)+(w),(m)->wx+(m)->ww) - MAX((x),(m)->wx)) \
                               * MAX(0, MIN((y)+(h),(m)->wy+(m)->wh) - MAX((y),(m)->wy)))
#define ISVISIBLE(C)            (((C)->tags & (C)->mon->tagset[(C)->mon->seltags]) && !(C)->ismin)
#define MOUSEMASK               (BUTTONMASK|PointerMotionMask)
#define DECW(X)                 (2 * ((X)->bw + (X)->fb)) /* what border and frame add */
#define DECH(X)                 (2 * ((X)->bw + (X)->fb) + (X)->th)
#define WIDTH(X)                ((X)->w + DECW(X))
#define HEIGHT(X)               ((X)->h + DECH(X))
#define MONFIELDS               7 /* longs saved per monitor by savemons() */
#define TAGMASK                 ((1 << LENGTH(tags)) - 1)
#define SUBTAG                  (LENGTH(tags) / 2)
#define TEXTW(X)                (drw_fontset_getwidth(drw, (X)) + lrpad)
#define STATUSSEP               '\037' /* dwmblocks: text before it shows on hover only */
#define ISSTATUSSIG(c)          ((unsigned char)(c) > LENGTH(colors) && (unsigned char)(c) < STATUSSEP)

/* enums */
enum { CurNormal, CurResize, CurMove, CurLast }; /* cursor */
enum { SchemeNorm, SchemeSel, SchemeWarn, SchemeDim, SchemeCaut, SchemeSnow, SchemeRain, SchemeSun }; /* color schemes */
enum { NetSupported, NetWMName, NetWMState, NetWMCheck,
       NetWMFullscreen, NetActiveWindow, NetWMWindowType,
       NetWMWindowTypeDialog, NetClientList, NetWMMaxV, NetWMMaxH, NetWMHidden,
       NetWMMoveResize, NetFrameExtents, NetWMWindowTypeSplash, NetWMWindowTypeDock,
       NetWMWindowTypeNotification, NetLast }; /* EWMH atoms */
enum { WMProtocols, WMDelete, WMState, WMTakeFocus, WMChangeState, WMLast }; /* default atoms */
enum { WFace, WLight, WHilite, WShadow, WDark, WText, WDim, WUrg, WActA, WActB, WInA, WInB,
       WFlag1, WFlag2, WFlag3, WFlag4, WLast }; /* win98.c colors */
enum { EdgeL = 1, EdgeR = 2, EdgeT = 4, EdgeB = 8, HitTitle = 16, HitMin, HitMax, HitClose };
enum { SnapTL = 1, SnapTR = 2, SnapBL = 4, SnapBR = 8, SnapAll = 15 }; /* quarters covered */
enum { ClkTagBar, ClkLtSymbol, ClkStatusText, ClkWinTitle,
       ClkClientWin, ClkRootWin, ClkLast }; /* clicks */

typedef union {
	int i;
	unsigned int ui;
	float f;
	const void *v;
} Arg;

typedef struct {
	unsigned int click;
	unsigned int mask;
	unsigned int button;
	void (*func)(const Arg *arg);
	const Arg arg;
} Button;

typedef struct Monitor Monitor;
typedef struct Client Client;
struct Client {
	char name[256];
	float mina, maxa;
	int x, y, w, h;
	int oldx, oldy, oldw, oldh;
	int basew, baseh, incw, inch, maxw, maxh, minw, minh, hintsvalid;
	int bw, oldbw;
	unsigned int tags;
	int isfixed, isfloating, isurgent, neverfocus, oldstate, isfullscreen;
	Client *next;
	Client *snext;
	Monitor *mon;
	Window win;
	int ridx; /* list position saved before a restart */
	Window frame, trans;        /* see win98.c */
	int decor, fb, th;          /* wants a frame; its edge and title height, 0 when off */
	int ismin, bydesk, snap;    /* minimized; by showdesktop(); quarters it is snapped to */
	int rx, ry, rw, rh, unsnap; /* geometry to return to, and that it is due */
	int dirty, down;            /* frame needs: 1 drawing, 2 only copying; title button held down */
	int notakefocus;            /* WM_PROTOCOLS lacks WM_TAKE_FOCUS */
	Pixmap cap;                 /* picture of the title bar */
	int capw;
	Cursor cur;
};

typedef struct {
	unsigned int mod;
	KeySym keysym;
	void (*func)(const Arg *);
	const Arg arg;
} Key;

typedef struct {
	const char *symbol;
	void (*arrange)(Monitor *);
} Layout;

struct Monitor {
	char ltsymbol[16];
	float mfact;
	int nmaster;
	int num;
	int by;               /* bar geometry */
	int mx, my, mw, mh;   /* screen size */
	int wx, wy, ww, wh;   /* window area  */
	unsigned int seltags;
	unsigned int sellt;
	unsigned int tagset[2];
	int showbar;
	int topbar;
	Client *clients;
	Client *sel;
	Client *stack;
	Monitor *next;
	Window barwin;
	Window taskwin;
	int ty, cascade; /* taskbar position, windows placed so far */
	const Layout *lt[2];
};

typedef struct {
	const char *class;
	const char *instance;
	const char *title;
	unsigned int tags;
	int isfloating;
	int monitor;
} Rule;

/* function declarations */
static void applyrules(Client *c);
static int applysizehints(Client *c, int *x, int *y, int *w, int *h, int interact);
static void arrange(Monitor *m);
static void arrangemon(Monitor *m);
static int barrierrelease(unsigned int mask, double dx, double dy);
static void attach(Client *c);
static void attachstack(Client *c);
static void buttonpress(XEvent *e);
static void checkotherwm(void);
static void cleanup(void);
static void cleanupmon(Monitor *mon);
static void clientmessage(XEvent *e);
static void configure(Client *c);
static void configurenotify(XEvent *e);
static void configurerequest(XEvent *e);
static Monitor *createmon(void);
static void cycleview(const Arg *arg);
static unsigned int defaulttags(Monitor *m);
static void destroynotify(XEvent *e);
static void detach(Client *c);
static void detachstack(Client *c);
static Monitor *dirtomon(int dir);
static void drawbar(Monitor *m);
static void drawbars(void);
static void drawstatus(void);
static void enternotify(XEvent *e);
static void expose(XEvent *e);
static void genericevent(XEvent *e);
static void focus(Client *c);
static void focusin(XEvent *e);
static void focuscol(const Arg *arg);
static void focusmon(const Arg *arg);
static void focusstack(const Arg *arg);
static Atom getatomprop(Client *c, Atom prop);
static int getrootptr(int *x, int *y);
static long getstate(Window w);
static int gettextprop(Window w, Atom atom, char *text, unsigned int size);
static void grabbuttons(Client *c, int focused);
static void grabkeys(void);
static void incnmaster(const Arg *arg);
static void keypress(XEvent *e);
static void killclient(const Arg *arg);
static void leavenotify(XEvent *e);
static void manage(Window w, XWindowAttributes *wa);
static void mappingnotify(XEvent *e);
static void maprequest(XEvent *e);
static void monocle(Monitor *m);
static void motionnotify(XEvent *e);
static void movemouse(const Arg *arg);
static Client *nexttiled(Client *c);
static void pop(Client *c);
static void propertynotify(XEvent *e);
static void quit(const Arg *arg);
static Monitor *recttomon(int x, int y, int w, int h);
static void resize(Client *c, int x, int y, int w, int h, int interact);
static void resizeclient(Client *c, int x, int y, int w, int h);
static void resizemouse(const Arg *arg);
static void restack(Monitor *m);
static void restoremons(void);
static void restorestate(Client *c);
static void run(void);
static void savemons(void);
static void savestate(Client *c, int idx);
static void scan(void);
static int sendevent(Client *c, Atom proto);
static void sendmon(Client *c, Monitor *m);
static void setclientstate(Client *c, long state);
static void setfocus(Client *c);
static void setfullscreen(Client *c, int fullscreen);
static void setlayout(const Arg *arg);
static void settile50(const Arg *arg);
static void setmfact(const Arg *arg);
static void setstext(void);
static void sighup(int unused);
static void sigterm(int unused);
static void setup(void);
static void seturgent(Client *c, int urg);
static void shiftview(const Arg *arg);
static void showhide(Client *c);
static void sigstatusbar(const Arg *arg);
static void spawn(const Arg *arg);
static int statussignal(int x);
static int statuswidth(char *s);
static void tag(const Arg *arg);
static void tagmon(const Arg *arg);
static void tile(Monitor *m);
static void togglebar(const Arg *arg);
static void togglefloating(const Arg *arg);
static void toggletag(const Arg *arg);
static void toggleview(const Arg *arg);
static void unfocus(Client *c, int setfocus);
static void unmanage(Client *c, int destroyed);
static void unmapnotify(XEvent *e);
static void updatebarpos(Monitor *m);
static void setupbarriers(void);
static void updatebarriers(void);
static void updatebars(void);
static void updateclientlist(void);
static int updategeom(void);
static void updatenumlockmask(void);
static void updatesizehints(Client *c);
static void updatestatus(void);
static void updatetitle(Client *c);
static void updatewindowtype(Client *c);
static void updatewmhints(Client *c);
static void view(const Arg *arg);
static Client *wintoclient(Window w);
static Monitor *wintomon(Window w);
static int xerror(Display *dpy, XErrorEvent *ee);
static int xerrordummy(Display *dpy, XErrorEvent *ee);
static int xerrorstart(Display *dpy, XErrorEvent *ee);
static void zoom(const Arg *arg);

/* win98.c */
static void activate(Client *c);
static void alttab(const Arg *arg);
static void applysnap(Client *c);
static void closeclient(Client *c);
static void fitin(Client *c);
static void framepress(Client *c, XButtonEvent *ev);
static int framehit(Client *c, int x, int y);
static Client *frametoclient(Window w);
static int isfree(Client *c);
static void keyrelease(XEvent *e);
static void lockscreen(const Arg *arg);
static void minimizeclient(Client *c);
static void movemon(const Arg *arg);
static void newdesk(const Arg *arg);
static void placenew(Client *c);
static void raiseclient(Client *c);
static int restorewin98(Client *c);
static void savenormal(Client *c);
static void savewin98(Client *c);
static void setdecor(Client *c, int on);
static void setmin(Client *c, int on);
static void setsnap(Client *c, int snap);
static void setupw98(void);
static void shiftclient(Client *c, int dx, int dy);
static void shiftdesk(const Arg *arg);
static void showdesktop(const Arg *arg);
static void showpreview(Monitor *m, Client *c, int snap);
static void snapkey(const Arg *arg);
static int snapzone(Monitor *m, int x, int y);
static void stackwin(Client *c);
static void startmenu(const Arg *arg);
static int startsmaximized(Client *c);
static void taskpress(XButtonEvent *ev);
static void togglemax(Client *c);
static void updatenetstate(Client *c);
static void w98flush(void);
static int wantsdecor(Client *c);
static int buttonheld(void);

/* variables */
static const char broken[] = "broken";
static char rawstext[512]; /* status text as published by dwmblocks */
static char stext[512];    /* the variant currently drawn on the bar */
static int statussig;
static int statushover;
static int statusdirty = 1;  /* statuspm needs drawing */
static int statusw;          /* width of the status, as in statuspm */
static Pixmap statuspm;
static int screen;
static int sw, sh;           /* X display screen geometry width, height */
static int bh;               /* bar height */
static int lrpad;            /* sum of left and right padding for text */
static int tbh, titleh;      /* taskbar height, height of a title bar */
static int bardirty = 1, taskdirty = 1; /* bars, taskbars need drawing */
static int supertap;         /* Super pressed, nothing else since */
static int superheld;        /* Super holds the keyboard grab */
static Cursor edgecur[16];   /* by Edge bits */
static Atom motifhints;
static int (*xerrorxlib)(Display *, XErrorEvent *);
static unsigned int numlockmask = 0;
static void (*handler[LASTEvent]) (XEvent *) = {
	[ButtonPress] = buttonpress,
	[ClientMessage] = clientmessage,
	[ConfigureRequest] = configurerequest,
	[ConfigureNotify] = configurenotify,
	[DestroyNotify] = destroynotify,
	[EnterNotify] = enternotify,
	[Expose] = expose,
	[GenericEvent] = genericevent,
	[FocusIn] = focusin,
	[KeyPress] = keypress,
	[KeyRelease] = keyrelease,
	[LeaveNotify] = leavenotify,
	[MappingNotify] = mappingnotify,
	[MapRequest] = maprequest,
	[MotionNotify] = motionnotify,
	[PropertyNotify] = propertynotify,
	[UnmapNotify] = unmapnotify
};
static Atom wmatom[WMLast], netatom[NetLast];
static Atom dwmtags, dwmmons;
static PointerBarrier *barriers;
static int nbarriers, xi2opcode;
static int restart = 0;
static int restoring = 0; /* scan() after a restart */
static int running = 1;
static Cur *cursor[CurLast];
static Clr **scheme;
static Display *dpy;
static Drw *drw;
static Monitor *mons, *selmon;
static Window root, wmcheckwin;

/* configuration, allows nested code to access above variables */
#include "config.h"

/* compile-time check if all tags fit into an unsigned int bit array. */
struct NumTags { char limitexceeded[LENGTH(tags) > 31 ? -1 : 1]; };

/* function implementations */
void
applyrules(Client *c)
{
	const char *class, *instance;
	unsigned int i;
	const Rule *r;
	Monitor *m;
	XClassHint ch = { NULL, NULL };

	/* rule matching */
	c->isfloating = 0;
	c->tags = 0;
	XGetClassHint(dpy, c->win, &ch);
	class    = ch.res_class ? ch.res_class : broken;
	instance = ch.res_name  ? ch.res_name  : broken;

	for (i = 0; i < LENGTH(rules); i++) {
		r = &rules[i];
		if ((!r->title || strstr(c->name, r->title))
		&& (!r->class || strstr(class, r->class))
		&& (!r->instance || strstr(instance, r->instance)))
		{
			c->isfloating = r->isfloating;
			c->tags |= r->tags;
			for (m = mons; m && m->num != r->monitor; m = m->next);
			if (m)
				c->mon = m;
		}
	}
	if (ch.res_class)
		XFree(ch.res_class);
	if (ch.res_name)
		XFree(ch.res_name);
	c->tags = c->tags & TAGMASK ? c->tags & TAGMASK : defaulttags(c->mon);
}

int
applysizehints(Client *c, int *x, int *y, int *w, int *h, int interact)
{
	int baseismin;
	Monitor *m = c->mon;

	/* set minimum possible */
	*w = MAX(1, *w);
	*h = MAX(1, *h);
	if (interact) {
		if (*x > sw)
			*x = sw - WIDTH(c);
		if (*y > sh)
			*y = sh - HEIGHT(c);
		if (*x + *w + DECW(c) < 0)
			*x = 0;
		if (*y + *h + DECH(c) < 0)
			*y = 0;
	} else {
		if (*x >= m->wx + m->ww)
			*x = m->wx + m->ww - WIDTH(c);
		if (*y >= m->wy + m->wh)
			*y = m->wy + m->wh - HEIGHT(c);
		if (*x + *w + DECW(c) <= m->wx)
			*x = m->wx;
		if (*y + *h + DECH(c) <= m->wy)
			*y = m->wy;
	}
	if (*h < bh)
		*h = bh;
	if (*w < bh)
		*w = bh;
	if (resizehints || c->isfloating || !c->mon->lt[c->mon->sellt]->arrange) {
		if (!c->hintsvalid)
			updatesizehints(c);
		/* see last two sentences in ICCCM 4.1.2.3 */
		baseismin = c->basew == c->minw && c->baseh == c->minh;
		if (!baseismin) { /* temporarily remove base dimensions */
			*w -= c->basew;
			*h -= c->baseh;
		}
		/* adjust for aspect limits */
		if (c->mina > 0 && c->maxa > 0) {
			if (c->maxa < (float)*w / *h)
				*w = *h * c->maxa + 0.5;
			else if (c->mina < (float)*h / *w)
				*h = *w * c->mina + 0.5;
		}
		if (baseismin) { /* increment calculation requires this */
			*w -= c->basew;
			*h -= c->baseh;
		}
		/* adjust for increment value */
		if (c->incw)
			*w -= *w % c->incw;
		if (c->inch)
			*h -= *h % c->inch;
		/* restore base dimensions */
		*w = MAX(*w + c->basew, c->minw);
		*h = MAX(*h + c->baseh, c->minh);
		if (c->maxw)
			*w = MIN(*w, c->maxw);
		if (c->maxh)
			*h = MIN(*h, c->maxh);
	}
	return *x != c->x || *y != c->y || *w != c->w || *h != c->h;
}

void
arrange(Monitor *m)
{
	taskdirty = 1;
	if (m)
		showhide(m->stack);
	else for (m = mons; m; m = m->next)
		showhide(m->stack);
	if (m) {
		arrangemon(m);
		restack(m);
	} else for (m = mons; m; m = m->next)
		arrangemon(m);
}

void
arrangemon(Monitor *m)
{
	strncpy(m->ltsymbol, m->lt[m->sellt]->symbol, sizeof m->ltsymbol);
	if (m->lt[m->sellt]->arrange)
		m->lt[m->sellt]->arrange(m);
}

void
attach(Client *c)
{
	Client **tc = &c->mon->clients;

	if (restoring) /* keep the list order saved before the restart */
		for (; *tc && (*tc)->ridx < c->ridx; tc = &(*tc)->next);
	c->next = *tc;
	*tc = c;
}

void
attachstack(Client *c)
{
	c->snext = c->mon->stack;
	c->mon->stack = c;
}

void
buttonpress(XEvent *e)
{
	unsigned int i, x, click, occ = 0;
	Arg arg = {0};
	Client *c;
	Monitor *m;
	XButtonPressedEvent *ev = &e->xbutton;

	click = ClkRootWin;
	supertap = 0;
	/* focus monitor if necessary */
	if ((m = wintomon(ev->window)) && m != selmon) {
		unfocus(selmon->sel, 1);
		selmon = m;
		focus(NULL);
	}
	if ((c = frametoclient(ev->window))) {
		framepress(c, ev);
		return;
	}
	if (ev->window == selmon->taskwin) {
		taskpress(ev);
		return;
	}
	if (ev->window == selmon->barwin) {
		i = x = 0;
		for (c = selmon->clients; c; c = c->next)
			occ |= c->tags;
		do {
			/* skip the tags drawbar did not draw */
			if (!(occ & 1 << i || selmon->tagset[selmon->seltags] & 1 << i))
				continue;
			x += TEXTW(tags[i]);
		} while (ev->x >= x && ++i < LENGTH(tags));
		if (i < LENGTH(tags)) {
			click = ClkTagBar;
			arg.ui = 1 << i;
		} else if (ev->x < x + TEXTW(selmon->ltsymbol))
			click = ClkLtSymbol;
		else if (ev->x > selmon->ww - statuswidth(stext) - 2) {
			click = ClkStatusText;
			statussig = statussignal(ev->x);
		}
		else
			click = ClkWinTitle;
	} else if ((c = wintoclient(ev->window))) {
		focus(c);
		restack(selmon);
		XAllowEvents(dpy, ReplayPointer, CurrentTime);
		click = ClkClientWin;
	}
	for (i = 0; i < LENGTH(buttons); i++)
		if (click == buttons[i].click && buttons[i].func && buttons[i].button == ev->button
		&& CLEANMASK(buttons[i].mask) == CLEANMASK(ev->state))
			buttons[i].func(click == ClkTagBar && buttons[i].arg.i == 0 ? &arg : &buttons[i].arg);
}

void
checkotherwm(void)
{
	xerrorxlib = XSetErrorHandler(xerrorstart);
	/* this causes an error if some other window manager is running */
	XSelectInput(dpy, DefaultRootWindow(dpy), SubstructureRedirectMask);
	XSync(dpy, False);
	XSetErrorHandler(xerror);
	XSync(dpy, False);
}

void
cleanup(void)
{
	Arg a = {.ui = ~0};
	Layout foo = { "", NULL };
	Monitor *m;
	size_t i;

	view(&a);
	selmon->lt[selmon->sellt] = &foo;
	for (m = mons; m; m = m->next)
		while (m->stack)
			unmanage(m->stack, 0);
	XUngrabKey(dpy, AnyKey, AnyModifier, root);
	while (mons)
		cleanupmon(mons);
	for (i = 0; i < CurLast; i++)
		drw_cur_free(drw, cursor[i]);
	for (i = 0; i < LENGTH(colors); i++)
		drw_scm_free(drw, scheme[i], 3);
	free(scheme);
	XDestroyWindow(dpy, wmcheckwin);
	drw_free(drw);
	XSync(dpy, False);
	XSetInputFocus(dpy, PointerRoot, RevertToPointerRoot, CurrentTime);
	XDeleteProperty(dpy, root, netatom[NetActiveWindow]);
}

void
cleanupmon(Monitor *mon)
{
	Monitor *m;

	if (mon == mons)
		mons = mons->next;
	else {
		for (m = mons; m && m->next != mon; m = m->next);
		m->next = mon->next;
	}
	XUnmapWindow(dpy, mon->barwin);
	XDestroyWindow(dpy, mon->barwin);
	XDestroyWindow(dpy, mon->taskwin);
	free(mon);
}

void
clientmessage(XEvent *e)
{
	XClientMessageEvent *cme = &e->xclient;
	Client *c = wintoclient(cme->window);

	if (!c)
		return;
	if (cme->message_type == netatom[NetWMState]) {
		if (cme->data.l[1] == netatom[NetWMFullscreen]
		|| cme->data.l[2] == netatom[NetWMFullscreen])
			setfullscreen(c, (cme->data.l[0] == 1 /* _NET_WM_STATE_ADD    */
				|| (cme->data.l[0] == 2 /* _NET_WM_STATE_TOGGLE */ && !c->isfullscreen)));
		else if ((cme->data.l[1] == netatom[NetWMMaxV] || cme->data.l[2] == netatom[NetWMMaxV])
		&& isfree(c)) {
			setsnap(c, cme->data.l[0] == 1 || (cme->data.l[0] == 2 && c->snap != SnapAll)
				? SnapAll : 0);
			arrange(c->mon);
		}
	} else if (cme->message_type == wmatom[WMChangeState]) {
		if (cme->data.l[0] == IconicState && !c->ismin)
			minimizeclient(c);
	} else if (cme->message_type == netatom[NetWMMoveResize]) {
		/* a client that draws its own title bar hands the drag over */
		static const int edge[8] = { EdgeT|EdgeL, EdgeT, EdgeT|EdgeR, EdgeR,
			EdgeB|EdgeR, EdgeB, EdgeB|EdgeL, EdgeL };

		if (c != selmon->sel)
			activate(c);
		if (cme->data.l[2] == 8)
			movemouse(&(Arg){0});
		else if (cme->data.l[2] >= 0 && cme->data.l[2] < 8)
			resizemouse(&(Arg){.i = edge[cme->data.l[2]]});
	} else if (cme->message_type == netatom[NetActiveWindow]) {
		if (c != selmon->sel && !c->isurgent)
			seturgent(c, 1);
	}
}

void
configure(Client *c)
{
	XConfigureEvent ce;

	ce.type = ConfigureNotify;
	ce.display = dpy;
	ce.event = c->win;
	ce.window = c->win;
	ce.x = c->x + c->fb;
	ce.y = c->y + c->fb + c->th;
	ce.width = c->w;
	ce.height = c->h;
	ce.border_width = c->bw;
	ce.above = None;
	ce.override_redirect = False;
	XSendEvent(dpy, c->win, False, StructureNotifyMask, (XEvent *)&ce);
}

void
configurenotify(XEvent *e)
{
	Monitor *m;
	Client *c;
	XConfigureEvent *ev = &e->xconfigure;
	int dirty;

	/* TODO: updategeom handling sucks, needs to be simplified */
	if (ev->window == root) {
		dirty = (sw != ev->width || sh != ev->height);
		sw = ev->width;
		sh = ev->height;
		if (updategeom() || dirty) {
			drw_resize(drw, sw, MAX(MAX(bh, tbh), framepx + titleh));
			updatebars();
			for (m = mons; m; m = m->next) {
				for (c = m->clients; c; c = c->next)
					if (c->isfullscreen)
						resizeclient(c, m->mx, m->my, m->mw, m->mh);
					else
						fitin(c);
				XMoveResizeWindow(dpy, m->barwin, m->wx, m->by, m->ww, bh);
				XMoveResizeWindow(dpy, m->taskwin, m->wx, m->ty, m->ww, tbh);
			}
			focus(NULL);
			arrange(NULL);
		}
	}
}

void
configurerequest(XEvent *e)
{
	Client *c;
	Monitor *m;
	XConfigureRequestEvent *ev = &e->xconfigurerequest;
	XWindowChanges wc;

	if ((c = wintoclient(ev->window))) {
		if (ev->value_mask & CWBorderWidth && !c->fb)
			c->bw = ev->border_width;
		else if (isfree(c) && !c->snap && !c->isfullscreen) {
			int x = ev->value_mask & CWX ? ev->x : c->x;
			int y = ev->value_mask & CWY ? ev->y : c->y;
			int w = ev->value_mask & CWWidth ? ev->width : c->w;
			int h = ev->value_mask & CWHeight ? ev->height : c->h;

			m = c->mon;
			if (x + w + DECW(c) > m->mx + m->mw || x < m->mx)
				x = m->wx + MAX(0, (m->ww - w - DECW(c)) / 2); /* center in x direction */
			if (y + h + DECH(c) > m->my + m->mh || y < m->wy)
				y = m->wy + MAX(0, (m->wh - h - DECH(c)) / 2); /* center in y direction */
			resizeclient(c, x, y, w, h);
		} else
			configure(c);
	} else {
		wc.x = ev->x;
		wc.y = ev->y;
		wc.width = ev->width;
		wc.height = ev->height;
		wc.border_width = ev->border_width;
		wc.sibling = ev->above;
		wc.stack_mode = ev->detail;
		XConfigureWindow(dpy, ev->window, ev->value_mask, &wc);
	}
	XSync(dpy, False);
}

Monitor *
createmon(void)
{
	Monitor *m;

	m = ecalloc(1, sizeof(Monitor));
	m->tagset[0] = m->tagset[1] = 1;
	m->mfact = mfact;
	m->nmaster = nmaster;
	m->showbar = showbar;
	m->topbar = topbar;
	m->lt[0] = &layouts[1]; /* floating, like Windows; Mod+t tiles */
	m->lt[1] = &layouts[0];
	strncpy(m->ltsymbol, m->lt[0]->symbol, sizeof m->ltsymbol);
	return m;
}

/* Pressing a tag again walks N -> N and N.1 -> N.1 -> N, where N.1 is the tag
 * SUBTAG places higher. The walk edits the shown tagset in place, as
 * toggleview() does, so view(0) still returns to the tag seen before N. */
void
cycleview(const Arg *arg)
{
	unsigned int both = arg->ui | (arg->ui << SUBTAG & TAGMASK);
	unsigned int *cur = &selmon->tagset[selmon->seltags];

	if (*cur & ~both) {
		view(arg);
		return;
	}
	*cur = *cur == arg->ui ? both : *cur == both ? both & ~arg->ui : arg->ui;
	focus(NULL);
	arrange(selmon);
}

/* A window that arrives while N and N.1 are both shown belongs to N alone,
 * otherwise it would stay on screen in either layer. */
unsigned int
defaulttags(Monitor *m)
{
	unsigned int shown = m->tagset[m->seltags], base = shown & (TAGMASK >> SUBTAG);

	return base && !(base & (base - 1)) && shown == (base | base << SUBTAG) ? base : shown;
}

void
destroynotify(XEvent *e)
{
	Client *c;
	XDestroyWindowEvent *ev = &e->xdestroywindow;

	if ((c = wintoclient(ev->window)))
		unmanage(c, 1);
}

void
detach(Client *c)
{
	Client **tc;

	for (tc = &c->mon->clients; *tc && *tc != c; tc = &(*tc)->next);
	*tc = c->next;
}

void
detachstack(Client *c)
{
	Client **tc, *t;

	for (tc = &c->mon->stack; *tc && *tc != c; tc = &(*tc)->snext);
	*tc = c->snext;

	if (c == c->mon->sel) {
		for (t = c->mon->stack; t && !ISVISIBLE(t); t = t->snext);
		c->mon->sel = t;
	}
}

Monitor *
dirtomon(int dir)
{
	Monitor *m, *t = selmon;

	/* nearest monitor that way, or selmon when there is none: cycling would
	 * send Mod+Up from the upper screen down to the lower one */
	for (m = mons; m; m = m->next)
		if (dir * (m->mx + m->my - selmon->mx - selmon->my) > 0
		&& (t == selmon || dir * (m->mx + m->my - t->mx - t->my) < 0))
			t = m;
	return t;
}

void
drawbar(Monitor *m)
{
	int x, w, tw = 0;
	int boxs = drw->fonts->h / 9;
	int boxw = drw->fonts->h / 6 + 2;
	unsigned int i, occ = 0, urg = 0;
	Client *c;

	if (!m->showbar)
		return;

	/* draw status first so it can be overdrawn by tags later */
	/* statusallmons: status is drawn on every monitor, not just the selected one */
	/* ponytail: stext holds one global hover variant, so hovering a block on the
	 * focused bar expands it on both. Cosmetic; a second plain-text buffer picked
	 * by (m == selmon) would fix it if it ever gets annoying. */
	if (statusdirty)
		drawstatus();
	tw = statusw;
	XCopyArea(dpy, statuspm, drw->drawable, drw->gc, 0, 0, tw, bh, m->ww - tw, 0);

	for (c = m->clients; c; c = c->next) {
		occ |= c->tags;
		if (c->isurgent)
			urg |= c->tags;
	}
	x = 0;
	for (i = 0; i < LENGTH(tags); i++) {
		/* vacant tags take no room on the bar */
		if (!(occ & 1 << i || m->tagset[m->seltags] & 1 << i))
			continue;
		w = TEXTW(tags[i]);
		drw_setscheme(drw, scheme[m->tagset[m->seltags] & 1 << i ? SchemeSel : SchemeNorm]);
		drw_text(drw, x, 0, w, bh, lrpad / 2, tags[i], urg & 1 << i);
		x += w;
	}
	w = TEXTW(m->ltsymbol);
	drw_setscheme(drw, scheme[SchemeNorm]);
	x = drw_text(drw, x, 0, w, bh, lrpad / 2, m->ltsymbol, 0);

	if ((w = m->ww - tw - x) > bh) {
		if (m->sel) {
			drw_setscheme(drw, scheme[m == selmon ? SchemeSel : SchemeNorm]);
			drw_text(drw, x, 0, w, bh, lrpad / 2, m->sel->name, 0);
			if (m->sel->isfloating)
				drw_rect(drw, x + boxs, boxs, boxw, boxw, m->sel->isfixed, 0);
		} else {
			drw_setscheme(drw, scheme[SchemeNorm]);
			drw_rect(drw, x, 0, w, bh, 1, 1);
		}
	}
	XCopyArea(dpy, drw->drawable, m->barwin, drw->gc, 0, 0, m->ww, bh, 0, 0); /* no XSync, unlike drw_map() */
}

/* the status text goes to a pixmap of its own: measuring and drawing it took most of
 * a desktop switch, and it only changes when dwmblocks or the pointer say so */
void
drawstatus(void)
{
	static int pmw;
	Drawable bar = drw->drawable;
	char *p, *seg, ctmp;
	int x = 0, w;

	statusdirty = 0;
	statusw = statuswidth(stext) + 2; /* 2px right padding */
	if (statusw > pmw) {
		if (statuspm)
			XFreePixmap(dpy, statuspm);
		pmw = statusw;
		statuspm = XCreatePixmap(dpy, root, pmw, bh, DefaultDepth(dpy, screen));
	}
	drw->drawable = statuspm;
	drw_setscheme(drw, scheme[SchemeNorm]);
	for (p = seg = stext; ; p++) {
		if (*p == '\0' || ((unsigned char)*p >= 1 && (unsigned char)*p <= LENGTH(colors)) || ISSTATUSSIG(*p)) {
			ctmp = *p;
			*p = '\0';
			w = ctmp ? TEXTW(seg) - lrpad : statusw - x;
			drw_text(drw, x, 0, w, bh, 0, seg, 0);
			x += w;
			*p = ctmp;
			if (!ctmp)
				break;
			if (!ISSTATUSSIG(ctmp))
				drw_setscheme(drw, scheme[(unsigned char)ctmp - 1]);
			seg = p + 1;
		}
	}
	drw->drawable = bar;
}

/* due once the event queue is empty, see w98flush(): one desktop switch used to
 * draw the bar twice */
void
drawbars(void)
{
	bardirty = 1;
}

void
enternotify(XEvent *e)
{
	Client *c;
	Monitor *m;
	XCrossingEvent *ev = &e->xcrossing;

	if ((ev->mode != NotifyNormal || ev->detail == NotifyInferior) && ev->window != root)
		return;
	if (!(c = wintoclient(ev->window)))
		c = frametoclient(ev->window);
	m = c ? c->mon : wintomon(ev->window);
	if (c && !m->lt[m->sellt]->arrange)
		c = NULL; /* overlapping windows: a click focuses, passing over them does not */
	if (m != selmon) {
		unfocus(selmon->sel, 1);
		selmon = m;
	} else if (!c || c == selmon->sel)
		return;
	focus(c);
}

void
expose(XEvent *e)
{
	Client *c;
	XExposeEvent *ev = &e->xexpose;

	if ((c = frametoclient(ev->window))) {
		if (!c->dirty)
			c->dirty = 2; /* same picture again */
		return;
	}
	taskdirty = 1;
	if (ev->count == 0)
		drawbars();
}

/* Let deliberate flicks through while ordinary edge hits stay fenced. */
int
barrierrelease(unsigned int mask, double dx, double dy)
{
	return (mask & MODKEY) || dx <= -12 || dx >= 12 || dy <= -12 || dy >= 12;
}

/* the pointer is fenced in by X11 barriers; MODKEY or a hard flick releases it */
void
genericevent(XEvent *e)
{
	XGenericEventCookie *cookie = &e->xcookie;
	XIBarrierEvent *b;
	Window dw;
	int di;
	unsigned int mask;

	if (cookie->extension != xi2opcode || !XGetEventData(dpy, cookie))
		return;
	b = cookie->data;
	/* the barrier event carries no modifier state, so ask for it */
	if (cookie->evtype == XI_BarrierHit
	&& XQueryPointer(dpy, root, &dw, &dw, &di, &di, &di, &di, &mask)
	&& barrierrelease(mask, b->dx, b->dy))
		XIBarrierReleasePointer(dpy, b->deviceid, b->barrier, b->eventid);
	XFreeEventData(dpy, cookie);
}

void
focus(Client *c)
{
	if (!c || !ISVISIBLE(c))
		for (c = selmon->stack; c && !ISVISIBLE(c); c = c->snext);
	if (selmon->sel && selmon->sel != c)
		unfocus(selmon->sel, 0);
	if (c) {
		if (c->mon != selmon)
			selmon = c->mon;
		if (c->isurgent)
			seturgent(c, 0);
		detachstack(c);
		attachstack(c);
		grabbuttons(c, 1);
		XSetWindowBorder(dpy, c->win, scheme[SchemeSel][ColBorder].pixel);
		setfocus(c);
	} else {
		XSetInputFocus(dpy, root, RevertToPointerRoot, CurrentTime);
		XDeleteProperty(dpy, root, netatom[NetActiveWindow]);
	}
	selmon->sel = c;
	if (c)
		c->dirty = 1;
	taskdirty = 1;
	drawbars();
}

/* there are some broken focus acquiring clients needing extra handling */
void
focusin(XEvent *e)
{
	XFocusChangeEvent *ev = &e->xfocus;

	/* our own key grabs: the focus has not moved */
	if (ev->mode == NotifyGrab || ev->mode == NotifyUngrab)
		return;

	if (selmon->sel && ev->window != selmon->sel->win)
		setfocus(selmon->sel);
}

void
focuscol(const Arg *arg)
{
	/* top window of the master (0) or stack (1) column */
	Client *c = nexttiled(selmon->clients);
	int i;

	for (i = arg->i ? selmon->nmaster : 0; c && i > 0; i--)
		c = nexttiled(c->next);
	if (c) {
		focus(c);
		restack(selmon);
	}
}

void
focusmon(const Arg *arg)
{
	Monitor *m;

	if (!mons->next)
		return;
	if ((m = dirtomon(arg->i)) == selmon)
		return;
	unfocus(selmon->sel, 0);
	selmon = m;
	focus(NULL);
	XWarpPointer(dpy, None, root, 0, 0, 0, 0, m->mx + m->mw / 2, m->my + m->mh / 2);
}

void
focusstack(const Arg *arg)
{
	Client *c = NULL, *i;

	if (!selmon->sel || (selmon->sel->isfullscreen && lockfullscreen))
		return;
	if (arg->i > 0) {
		for (c = selmon->sel->next; c && !ISVISIBLE(c); c = c->next);
		if (!c)
			for (c = selmon->clients; c && !ISVISIBLE(c); c = c->next);
	} else {
		for (i = selmon->clients; i != selmon->sel; i = i->next)
			if (ISVISIBLE(i))
				c = i;
		if (!c)
			for (; i; i = i->next)
				if (ISVISIBLE(i))
					c = i;
	}
	if (c) {
		focus(c);
		restack(selmon);
	}
}

Atom
getatomprop(Client *c, Atom prop)
{
	int format;
	unsigned long nitems, dl;
	unsigned char *p = NULL;
	Atom da, atom = None;

	if (XGetWindowProperty(dpy, c->win, prop, 0L, sizeof atom, False, XA_ATOM,
		&da, &format, &nitems, &dl, &p) == Success && p) {
		if (nitems > 0 && format == 32)
			atom = *(long *)p;
		XFree(p);
	}
	return atom;
}

int
getrootptr(int *x, int *y)
{
	int di;
	unsigned int dui;
	Window dummy;

	return XQueryPointer(dpy, root, &dummy, &dummy, x, y, &di, &di, &dui);
}

long
getstate(Window w)
{
	int format;
	long result = -1;
	unsigned char *p = NULL;
	unsigned long n, extra;
	Atom real;

	if (XGetWindowProperty(dpy, w, wmatom[WMState], 0L, 2L, False, wmatom[WMState],
		&real, &format, &n, &extra, &p) != Success)
		return -1;
	if (n != 0 && format == 32)
		result = *(long *)p;
	XFree(p);
	return result;
}

int
gettextprop(Window w, Atom atom, char *text, unsigned int size)
{
	char **list = NULL;
	int n;
	XTextProperty name;

	if (!text || size == 0)
		return 0;
	text[0] = '\0';
	if (!XGetTextProperty(dpy, w, &name, atom) || !name.nitems)
		return 0;
	if (name.encoding == XA_STRING) {
		strncpy(text, (char *)name.value, size - 1);
	} else if (XmbTextPropertyToTextList(dpy, &name, &list, &n) >= Success && n > 0 && *list) {
		strncpy(text, *list, size - 1);
		XFreeStringList(list);
	}
	text[size - 1] = '\0';
	XFree(name.value);
	return 1;
}

void
grabbuttons(Client *c, int focused)
{
	/* numlockmask is kept by grabkeys(): asking the server here cost every change of
	 * focus a round trip */
	{
		unsigned int i, j;
		unsigned int modifiers[] = { 0, LockMask, numlockmask, numlockmask|LockMask };
		XUngrabButton(dpy, AnyButton, AnyModifier, c->win);
		if (!focused)
			XGrabButton(dpy, AnyButton, AnyModifier, c->win, False,
				BUTTONMASK, GrabModeSync, GrabModeSync, None, None);
		for (i = 0; i < LENGTH(buttons); i++)
			if (buttons[i].click == ClkClientWin)
				for (j = 0; j < LENGTH(modifiers); j++)
					XGrabButton(dpy, buttons[i].button,
						buttons[i].mask | modifiers[j],
						c->win, False, BUTTONMASK,
						GrabModeAsync, GrabModeSync, None, None);
	}
}

void
grabkeys(void)
{
	updatenumlockmask();
	{
		unsigned int i, j, k;
		unsigned int modifiers[] = { 0, LockMask, numlockmask, numlockmask|LockMask };
		int start, end, skip;
		KeySym *syms;

		XUngrabKey(dpy, AnyKey, AnyModifier, root);
		XDisplayKeycodes(dpy, &start, &end);
		syms = XGetKeyboardMapping(dpy, start, end - start + 1, &skip);
		if (!syms)
			return;
		for (k = start; k <= end; k++)
		{
			if (syms[(k - start) * skip] == XK_Super_L || syms[(k - start) * skip] == XK_Super_R)
				for (j = 0; j < LENGTH(modifiers); j++)
					XGrabKey(dpy, k, modifiers[j], root, True, GrabModeAsync, GrabModeAsync);
			for (i = 0; i < LENGTH(keys); i++)
				/* skip modifier codes, we do that ourselves */
				if (keys[i].keysym == syms[(k - start) * skip])
					for (j = 0; j < LENGTH(modifiers); j++)
						XGrabKey(dpy, k,
							 keys[i].mod | modifiers[j],
							 root, True,
							 GrabModeAsync, GrabModeAsync);
		}
		XFree(syms);
	}
}

void
incnmaster(const Arg *arg)
{
	selmon->nmaster = MAX(selmon->nmaster + arg->i, 0);
	arrange(selmon);
}

#ifdef XINERAMA
static int
isuniquegeom(XineramaScreenInfo *unique, size_t n, XineramaScreenInfo *info)
{
	while (n--)
		if (unique[n].x_org == info->x_org && unique[n].y_org == info->y_org
		&& unique[n].width == info->width && unique[n].height == info->height)
			return 0;
	return 1;
}
#endif /* XINERAMA */

void
keypress(XEvent *e)
{
	unsigned int i;
	KeySym keysym;
	XKeyEvent *ev;

	ev = &e->xkey;
	keysym = XKeycodeToKeysym(dpy, (KeyCode)ev->keycode, 0);
	if (keysym == XK_Super_L || keysym == XK_Super_R) {
		supertap = superheld = 1;
		return;
	}
	supertap = 0;
	if (superheld) { /* Super alone holds the keyboard: hand it over to dmenu and friends */
		XUngrabKeyboard(dpy, CurrentTime);
		superheld = 0;
	}
	for (i = 0; i < LENGTH(keys); i++)
		if (keysym == keys[i].keysym
		&& CLEANMASK(keys[i].mod) == CLEANMASK(ev->state)
		&& keys[i].func)
			keys[i].func(&(keys[i].arg));
}

/* Super pressed and released with nothing in between opens the start menu */
void
keyrelease(XEvent *e)
{
	KeySym keysym = XKeycodeToKeysym(dpy, (KeyCode)e->xkey.keycode, 0);

	if (keysym != XK_Super_L && keysym != XK_Super_R)
		return;
	if (supertap)
		startmenu(NULL);
	supertap = superheld = 0;
}

void
closeclient(Client *c)
{
	if (!sendevent(c, wmatom[WMDelete])) {
		XGrabServer(dpy);
		XSetErrorHandler(xerrordummy);
		XSetCloseDownMode(dpy, DestroyAll);
		XKillClient(dpy, c->win);
		XSync(dpy, False);
		XSetErrorHandler(xerror);
		XUngrabServer(dpy);
	}
}

void
killclient(const Arg *arg)
{
	if (selmon->sel)
		closeclient(selmon->sel);
}

void
leavenotify(XEvent *e)
{
	/* root selects LeaveWindowMask too, so the bar check is required */
	if (e->xcrossing.window == selmon->barwin && statushover) {
		statushover = 0;
		setstext();
		drawbars();
	}
}

void
manage(Window w, XWindowAttributes *wa)
{
	Client *c, *t = NULL;
	Window trans = None;
	XWindowChanges wc;

	c = ecalloc(1, sizeof(Client));
	c->win = w;
	/* geometry */
	c->x = c->oldx = wa->x;
	c->y = c->oldy = wa->y;
	c->w = c->oldw = wa->width;
	c->h = c->oldh = wa->height;
	c->oldbw = wa->border_width;

	updatetitle(c);
	if (XGetTransientForHint(dpy, w, &trans) && (t = wintoclient(trans))) {
		c->mon = t->mon;
		c->tags = t->tags;
		c->trans = trans;
	} else {
		c->mon = selmon;
		applyrules(c);
	}
	restorestate(c);
	setdecor(c, c->decor = wantsdecor(c));
	if (!restoring)
		placenew(c);
	else if (!restorewin98(c)) { /* restarted from a dwm without frames */
		c->x -= c->fb;
		c->y -= c->fb + c->th;
		if (c->x + c->w <= 0) /* parked on a hidden tag, the old place is lost */
			placenew(c);
	}

	if (c->x + WIDTH(c) > c->mon->wx + c->mon->ww)
		c->x = c->mon->wx + c->mon->ww - WIDTH(c);
	if (c->y + HEIGHT(c) > c->mon->wy + c->mon->wh)
		c->y = c->mon->wy + c->mon->wh - HEIGHT(c);
	c->x = MAX(c->x, c->mon->wx);
	c->y = MAX(c->y, c->mon->wy);

	wc.border_width = c->bw;
	XConfigureWindow(dpy, w, CWBorderWidth, &wc);
	XSetWindowBorder(dpy, w, scheme[SchemeNorm][ColBorder].pixel);
	configure(c); /* propagates border_width, if size doesn't change */
	updatewindowtype(c);
	updatesizehints(c);
	updatewmhints(c);
	XSelectInput(dpy, w, EnterWindowMask|FocusChangeMask|PropertyChangeMask|StructureNotifyMask);
	grabbuttons(c, 0);
	if (!c->isfloating)
		c->isfloating = c->oldstate = trans != None || c->isfixed;
	if (!restoring && startsmaximized(c)) {
		savenormal(c);
		c->snap = SnapAll;
	}
	attach(c);
	attachstack(c);
	XChangeProperty(dpy, root, netatom[NetClientList], XA_WINDOW, 32, PropModeAppend,
		(unsigned char *) &(c->win), 1);
	XMoveResizeWindow(dpy, c->win, c->x + 2 * sw, c->y, c->w, c->h); /* some windows require this */
	setclientstate(c, c->ismin ? IconicState : NormalState);
	if (c->snap || c->ismin)
		updatenetstate(c);
	if (c->mon == selmon)
		unfocus(selmon->sel, 0);
	c->mon->sel = c;
	stackwin(c);
	arrange(c->mon);
	XMapWindow(dpy, c->win);
	focus(NULL);
}

void
mappingnotify(XEvent *e)
{
	XMappingEvent *ev = &e->xmapping;

	XRefreshKeyboardMapping(ev);
	if (ev->request != MappingPointer)
		grabkeys();
}

void
maprequest(XEvent *e)
{
	static XWindowAttributes wa;
	XMapRequestEvent *ev = &e->xmaprequest;

	if (!XGetWindowAttributes(dpy, ev->window, &wa) || wa.override_redirect)
		return;
	if (!wintoclient(ev->window))
		manage(ev->window, &wa);
}

void
monocle(Monitor *m)
{
	unsigned int n = 0;
	Client *c;

	for (c = m->clients; c; c = c->next)
		if (ISVISIBLE(c))
			n++;
	if (n > 0) /* override layout symbol */
		snprintf(m->ltsymbol, sizeof m->ltsymbol, "[%d]", n);
	for (c = nexttiled(m->clients); c; c = nexttiled(c->next))
		resize(c, m->wx, m->wy, m->ww - DECW(c), m->wh - DECH(c), 0);
}

void
motionnotify(XEvent *e)
{
	static Monitor *mon = NULL;
	Monitor *m;
	Client *c;
	Cursor cur;
	XMotionEvent *ev = &e->xmotion;

	if ((c = frametoclient(ev->window))) {
		cur = edgecur[framehit(c, ev->x, ev->y) & 15];
		if (framehit(c, ev->x, ev->y) >= HitTitle || !cur)
			cur = cursor[CurNormal]->cursor;
		if (cur != c->cur)
			XDefineCursor(dpy, c->frame, c->cur = cur);
		return;
	}
	if (ev->window == selmon->barwin) {
		/* same status region test as buttonpress()/drawbar() */
		int over = ev->x > selmon->ww - statuswidth(stext) - 2;

		if (over != statushover) {
			statushover = over;
			setstext();
			drawbars();
		}
		return;
	}
	if (ev->window != root)
		return;
	if ((m = recttomon(ev->x_root, ev->y_root, 1, 1)) != mon && mon) {
		unfocus(selmon->sel, 1);
		selmon = m;
		focus(NULL);
	}
	mon = m;
}

void
movemouse(const Arg *arg)
{
	int x, y, ocx, ocy, nx, ny, zone = 0, nz;
	Client *c;
	Monitor *m, *pm = selmon;
	XEvent ev;
	Time lasttime = 0;

	if (!(c = selmon->sel))
		return;
	if (c->isfullscreen) /* no support moving fullscreen windows by mouse */
		return;
	restack(selmon);
	ocx = c->x;
	ocy = c->y;
	if (XGrabPointer(dpy, root, False, MOUSEMASK, GrabModeAsync, GrabModeAsync,
		None, cursor[CurMove]->cursor, CurrentTime) != GrabSuccess)
		return;
	/* a click shorter than the way here has no release left to wait for */
	if (!getrootptr(&x, &y) || !buttonheld()) {
		XUngrabPointer(dpy, CurrentTime);
		return;
	}
	do {
		w98flush();
		/* GenericEvent has no mask bit, so XMaskEvent never yields a
		 * barrier hit: without this a MODKEY drag cannot leave the monitor */
		while (XCheckTypedEvent(dpy, GenericEvent, &ev))
			genericevent(&ev);
		XMaskEvent(dpy, MOUSEMASK|ExposureMask|SubstructureRedirectMask, &ev);
		switch(ev.type) {
		case ConfigureRequest:
		case Expose:
		case MapRequest:
			handler[ev.type](&ev);
			break;
		case MotionNotify:
			if ((ev.xmotion.time - lasttime) <= (1000 / refreshrate))
				continue;
			lasttime = ev.xmotion.time;

			nx = ocx + (ev.xmotion.x - x);
			ny = ocy + (ev.xmotion.y - y);
			pm = recttomon(ev.xmotion.x, ev.xmotion.y, 1, 1);
			if (abs(selmon->wx - nx) < snap)
				nx = selmon->wx;
			else if (abs((selmon->wx + selmon->ww) - (nx + WIDTH(c))) < snap)
				nx = selmon->wx + selmon->ww - WIDTH(c);
			if (abs((selmon->wy + selmon->wh) - (ny + HEIGHT(c))) < snap)
				ny = selmon->wy + selmon->wh - HEIGHT(c);
			ny = MAX(ny, pm->wy); /* the title bar never slides under the bar */
			if (abs(nx - c->x) > snap || abs(ny - c->y) > snap) {
				if (!isfree(c))
					togglefloating(NULL);
				if (c->snap) { /* tear it off: old size, still under the pointer */
					ocx = ev.xmotion.x - (ev.xmotion.x - c->x) * (c->rw + DECW(c)) / WIDTH(c);
					ocy = c->y;
					x = ev.xmotion.x;
					y = ev.xmotion.y;
					c->rx = ocx;
					c->ry = ocy;
					setsnap(c, 0);
					continue;
				}
			}
			if (isfree(c) && !c->snap) {
				resize(c, nx, ny, c->w, c->h, 1);
				if ((nz = snapzone(pm, ev.xmotion.x, ev.xmotion.y)) != zone)
					showpreview(pm, c, zone = nz);
			}
			break;
		}
	} while (ev.type != ButtonRelease);
	XUngrabPointer(dpy, CurrentTime);
	if (zone)
		showpreview(pm, c, 0);
	if ((m = zone ? pm : recttomon(c->x, c->y, c->w, c->h)) != selmon) {
		sendmon(c, m);
		selmon = m;
		focus(NULL);
	}
	if (zone)
		setsnap(c, zone);
}

Client *
nexttiled(Client *c)
{
	for (; c && (c->isfloating || !ISVISIBLE(c)); c = c->next);
	return c;
}

void
pop(Client *c)
{
	detach(c);
	attach(c);
	focus(c);
	arrange(c->mon);
}

void
propertynotify(XEvent *e)
{
	Client *c;
	Window trans;
	XPropertyEvent *ev = &e->xproperty;

	if ((ev->window == root) && (ev->atom == XA_WM_NAME))
		updatestatus();
	else if (ev->state == PropertyDelete)
		return; /* ignore */
	else if ((c = wintoclient(ev->window))) {
		switch(ev->atom) {
		default: break;
		case XA_WM_TRANSIENT_FOR:
			if (XGetTransientForHint(dpy, c->win, &trans) && wintoclient(trans)) {
				c->trans = trans;
				if (!c->isfloating && (c->isfloating = 1))
					arrange(c->mon);
			}
			break;
		case XA_WM_NORMAL_HINTS:
			c->hintsvalid = 0;
			break;
		case XA_WM_HINTS:
			updatewmhints(c);
			drawbars();
			break;
		}
		if (ev->atom == wmatom[WMProtocols])
			c->notakefocus = 0;
		if (ev->atom == XA_WM_NAME || ev->atom == netatom[NetWMName]) {
			updatetitle(c);
			c->dirty = taskdirty = 1;
			if (c == c->mon->sel)
				drawbars();
		}
		if (ev->atom == motifhints && !c->isfullscreen && c->decor != wantsdecor(c)) {
			setdecor(c, c->decor = !c->decor);
			stackwin(c);
			resizeclient(c, c->x, c->y, c->w, c->h);
			arrange(c->mon);
		}
		if (ev->atom == netatom[NetWMWindowType])
			updatewindowtype(c);
	}
}

void
quit(const Arg *arg)
{
	if(arg->i) restart = 1;
	running = 0;
}

Monitor *
recttomon(int x, int y, int w, int h)
{
	Monitor *m, *r = selmon;
	int a, area = 0;

	for (m = mons; m; m = m->next)
		if ((a = INTERSECT(x, y, w, h, m)) > area) {
			area = a;
			r = m;
		}
	return r;
}

void
resize(Client *c, int x, int y, int w, int h, int interact)
{
	if (applysizehints(c, &x, &y, &w, &h, interact))
		resizeclient(c, x, y, w, h);
}

void
resizeclient(Client *c, int x, int y, int w, int h)
{
	XWindowChanges wc;

	c->oldx = c->x; c->x = x;
	c->oldy = c->y; c->y = y;
	c->oldw = c->w; c->w = wc.width = w;
	c->oldh = c->h; c->h = wc.height = h;
	if (!ISVISIBLE(c)) /* resize it where showhide() parked it */
		x = WIDTH(c) * -2;
	wc.x = x + c->fb;
	wc.y = y + c->fb + c->th;
	wc.border_width = c->bw;
	XConfigureWindow(dpy, c->win, CWX|CWY|CWWidth|CWHeight|CWBorderWidth, &wc);
	if (c->th) {
		XMoveResizeWindow(dpy, c->frame, x, y, WIDTH(c), HEIGHT(c));
		if (c->w != c->oldw || c->h != c->oldh)
			c->dirty = 1;
	}
	configure(c);
	XSync(dpy, False);
}

/* arg->i says which edges follow the pointer, 0 picks the corner nearest to it */
void
resizemouse(const Arg *arg)
{
	int x, y, ox, oy, ow, oh, nx, ny, nw, nh, edge = arg->i;
	Client *c;
	Monitor *m;
	XEvent ev;
	Time lasttime = 0;

	if (!(c = selmon->sel))
		return;
	if (c->isfullscreen) /* no support resizing fullscreen windows by mouse */
		return;
	restack(selmon);
	ox = c->x;
	oy = c->y;
	ow = c->w;
	oh = c->h;
	if (!getrootptr(&x, &y))
		return;
	if (!edge)
		edge = (x < ox + WIDTH(c) / 2 ? EdgeL : EdgeR) | (y < oy + HEIGHT(c) / 2 ? EdgeT : EdgeB);
	if (XGrabPointer(dpy, root, False, MOUSEMASK, GrabModeAsync, GrabModeAsync,
		None, edgecur[edge], CurrentTime) != GrabSuccess)
		return;
	if (!buttonheld()) {
		XUngrabPointer(dpy, CurrentTime);
		return;
	}
	do {
		w98flush();
		/* GenericEvent has no mask bit, so XMaskEvent never yields a
		 * barrier hit: without this a MODKEY drag cannot leave the monitor */
		while (XCheckTypedEvent(dpy, GenericEvent, &ev))
			genericevent(&ev);
		XMaskEvent(dpy, MOUSEMASK|ExposureMask|SubstructureRedirectMask, &ev);
		switch(ev.type) {
		case ConfigureRequest:
		case Expose:
		case MapRequest:
			handler[ev.type](&ev);
			break;
		case MotionNotify:
			if ((ev.xmotion.time - lasttime) <= (1000 / refreshrate))
				continue;
			lasttime = ev.xmotion.time;

			nx = ox;
			ny = oy;
			nw = ow + (edge & EdgeR ? ev.xmotion.x - x : edge & EdgeL ? x - ev.xmotion.x : 0);
			nh = oh + (edge & EdgeB ? ev.xmotion.y - y : edge & EdgeT ? y - ev.xmotion.y : 0);
			if (!isfree(c) && (abs(nw - c->w) > snap || abs(nh - c->h) > snap))
				togglefloating(NULL);
			if (!isfree(c))
				break;
			if (c->snap) { /* the size under the hand is the new normal size */
				c->snap = 0;
				c->dirty = 1;
				updatenetstate(c);
			}
			nw = MAX(nw, c->th * 6);
			applysizehints(c, &nx, &ny, &nw, &nh, 1);
			if (edge & EdgeL)
				nx = ox + ow - nw;
			if (edge & EdgeT)
				ny = oy + oh - nh;
			if (nx != c->x || ny != c->y || nw != c->w || nh != c->h)
				resizeclient(c, nx, ny, nw, nh);
			break;
		}
	} while (ev.type != ButtonRelease);
	XUngrabPointer(dpy, CurrentTime);
	while (XCheckMaskEvent(dpy, EnterWindowMask, &ev));
	if ((m = recttomon(c->x, c->y, c->w, c->h)) != selmon) {
		sendmon(c, m);
		selmon = m;
		focus(NULL);
	}
}

void
restack(Monitor *m)
{
	Client *c;
	XEvent ev;
	XWindowChanges wc;
	int floating;

	drawbars();
	if (!m->sel)
		return;
	if (m->lt[m->sellt]->arrange) {
		wc.stack_mode = Below;
		wc.sibling = m->taskwin;
		for (floating = 1; floating >= 0; floating--)
			for (c = m->stack; c; c = c->snext)
				if (c->isfloating == floating && !c->isfullscreen && ISVISIBLE(c)) {
					XConfigureWindow(dpy, c->win, CWSibling|CWStackMode, &wc);
					wc.sibling = c->win;
					if (c->th) {
						XConfigureWindow(dpy, c->frame, CWSibling|CWStackMode, &wc);
						wc.sibling = c->frame;
					}
				}
	}
	if (isfree(m->sel))
		raiseclient(m->sel);
	XSync(dpy, False);
	while (XCheckMaskEvent(dpy, EnterWindowMask, &ev));
}

void
restoremons(void)
{
	unsigned long n, extra, i;
	unsigned char *p = NULL;
	long *v;
	Atom real;
	int format;
	Monitor *m;
	Client *c;

	if (XGetWindowProperty(dpy, root, dwmmons, 0L, 2L + MONFIELDS * 64, False,
			XA_CARDINAL, &real, &format, &n, &extra, &p) != Success || !p)
		return;
	v = (long *)p;
	for (i = 0, m = mons; m; m = m->next)
		i++;
	if (n != 2 + MONFIELDS * i) { /* saved by another build: garbage, not state */
		XFree(p);
		return;
	}
	unfocus(selmon->sel, 0);
	/* m->num is the position in mons (updategeom numbers 0..n-1), so walking
	 * both in step is the same match, minus a field and a search */
	for (i = 2, m = mons; m; i += MONFIELDS, m = m->next) {
		if (v[i] & TAGMASK)
			m->tagset[0] = v[i] & TAGMASK;
		if (v[i + 1] & TAGMASK)
			m->tagset[1] = v[i + 1] & TAGMASK;
		if (v[i + 2] >= 0 && v[i + 2] < LENGTH(layouts))
			m->lt[0] = &layouts[v[i + 2]];
		if (v[i + 3] >= 0 && v[i + 3] < LENGTH(layouts))
			m->lt[1] = &layouts[v[i + 3]];
		strncpy(m->ltsymbol, m->lt[0]->symbol, sizeof m->ltsymbol);
		if (v[i + 4])
			memcpy(&m->mfact, &v[i + 4], sizeof(float));
		m->nmaster = MAX(v[i + 5], 0);
		if (m->showbar != (v[i + 6] != 0)) { /* same steps as togglebar() */
			m->showbar = v[i + 6] != 0;
			updatebarpos(m);
			XMoveResizeWindow(dpy, m->barwin, m->wx, m->by, m->ww, bh);
		}
		if (m->num == v[0])
			selmon = m;
	}
	if ((c = wintoclient(v[1])) && c->mon == selmon) {
		detachstack(c); /* focus() reads the stack, and m->sel on any other
				 * monitor is overwritten the first time you go there */
		attachstack(c);
	}
	XFree(p); /* v points into p */
	focus(selmon->stack);
	arrange(NULL);
}

void
restorestate(Client *c)
{
	unsigned long n, extra;
	unsigned char *p = NULL;
	long *v;
	Atom real;
	int format;
	Monitor *m;

	/* a dwm restart re-manages every live window: put it back where it was */
	if (XGetWindowProperty(dpy, c->win, dwmtags, 0L, 4L, False, XA_CARDINAL,
			&real, &format, &n, &extra, &p) != Success || !p)
		return;
	v = (long *)p;
	if (n >= 1 && (v[0] & TAGMASK))
		c->tags = v[0] & TAGMASK;
	if (n == 4) {
		for (m = mons; m && m->num != v[1]; m = m->next);
		if (m) /* a missing monitor (dock unplugged) keeps selmon */
			c->mon = m;
		c->isfloating = v[2] != 0;
		c->ridx = v[3];
	}
	XFree(p);
}

void
run(void)
{
	XEvent ev;
	/* main event loop */
	XSync(dpy, False);
	while (running) {
		if (!XPending(dpy))
			w98flush();
		if (XNextEvent(dpy, &ev))
			break;
		if (handler[ev.type])
			handler[ev.type](&ev); /* call handler */
	}
}

void
savemons(void)
{
	Monitor *m;
	Client *c;
	int n = 2, i;
	long *v; /* format 32 properties are written as long by Xlib */

	for (m = mons; m; m = m->next)
		n += MONFIELDS;
	v = ecalloc(n, sizeof(long));
	v[0] = selmon->num;
	v[1] = selmon->sel ? selmon->sel->win : None;
	/* seltags and sellt are plain 0/1 indices: store the selected slot first
	 * and both restore into slot 0, which is where createmon() leaves them */
	for (m = mons, n = 2; m; m = m->next, n += MONFIELDS) {
		v[n] = m->tagset[m->seltags];
		v[n + 1] = m->tagset[!m->seltags];
		v[n + 2] = m->lt[m->sellt] - layouts;
		v[n + 3] = m->lt[!m->sellt] - layouts;
		memcpy(&v[n + 4], &m->mfact, sizeof(float)); /* raw bits: any decimal rounding drifts tile() by a pixel */
		v[n + 5] = m->nmaster;
		v[n + 6] = m->showbar;
		for (c = m->clients, i = 0; c; c = c->next)
			savestate(c, i++);
	}
	XChangeProperty(dpy, root, dwmmons, XA_CARDINAL, 32,
		PropModeReplace, (unsigned char *)v, n);
	free(v);
	XSync(dpy, False); /* execvp() follows; an unflushed buffer would lose it all */
}

void
savestate(Client *c, int idx)
{
	long v[4] = { c->tags, c->mon->num, c->isfloating, idx };

	XChangeProperty(dpy, c->win, dwmtags, XA_CARDINAL, 32,
		PropModeReplace, (unsigned char *)v, 4);
	savewin98(c);
}

void
scan(void)
{
	unsigned int i, num;
	Window d1, d2, *wins = NULL;
	XWindowAttributes wa;

	if (XQueryTree(dpy, root, &d1, &d2, &wins, &num)) {
		for (i = 0; i < num; i++) {
			if (!XGetWindowAttributes(dpy, wins[i], &wa)
			|| wa.override_redirect || XGetTransientForHint(dpy, wins[i], &d1))
				continue;
			if (wa.map_state == IsViewable || getstate(wins[i]) == IconicState)
				manage(wins[i], &wa);
		}
		for (i = 0; i < num; i++) { /* now the transients */
			if (!XGetWindowAttributes(dpy, wins[i], &wa))
				continue;
			if (XGetTransientForHint(dpy, wins[i], &d1)
			&& (wa.map_state == IsViewable || getstate(wins[i]) == IconicState))
				manage(wins[i], &wa);
		}
		if (wins)
			XFree(wins);
	}
}

void
sendmon(Client *c, Monitor *m)
{
	if (c->mon == m)
		return;
	unfocus(c, 1);
	detach(c);
	detachstack(c);
	/* same place on the other screen, unless the mouse has already put it there */
	if (!c->isfullscreen && recttomon(c->x, c->y, WIDTH(c), HEIGHT(c)) != m) {
		shiftclient(c, m->mx - c->mon->mx, m->my - c->mon->my);
		c->mon = m;
		fitin(c);
	}
	c->mon = m;
	c->tags = defaulttags(m); /* assign tags of target monitor */
	attach(c);
	attachstack(c);
	if (c->isfullscreen)
		resizeclient(c, m->mx, m->my, m->mw, m->mh);
	focus(NULL);
	arrange(NULL);
}

void
setclientstate(Client *c, long state)
{
	long data[] = { state, None };

	XChangeProperty(dpy, c->win, wmatom[WMState], wmatom[WMState], 32,
		PropModeReplace, (unsigned char *)data, 2);
}

int
sendevent(Client *c, Atom proto)
{
	int n;
	Atom *protocols;
	int exists = 0;
	XEvent ev;

	if (XGetWMProtocols(dpy, c->win, &protocols, &n)) {
		while (!exists && n--)
			exists = protocols[n] == proto;
		XFree(protocols);
	}
	if (exists) {
		ev.type = ClientMessage;
		ev.xclient.window = c->win;
		ev.xclient.message_type = wmatom[WMProtocols];
		ev.xclient.format = 32;
		ev.xclient.data.l[0] = proto;
		ev.xclient.data.l[1] = CurrentTime;
		XSendEvent(dpy, c->win, False, NoEventMask, &ev);
	}
	return exists;
}

void
setfocus(Client *c)
{
	if (!c->neverfocus)
		XSetInputFocus(dpy, c->win, RevertToPointerRoot, CurrentTime);
	XChangeProperty(dpy, root, netatom[NetActiveWindow], XA_WINDOW, 32,
		PropModeReplace, (unsigned char *)&c->win, 1);
	if (!c->notakefocus) /* else asking again costs a round trip */
		c->notakefocus = !sendevent(c, wmatom[WMTakeFocus]);
}

void
setfullscreen(Client *c, int fullscreen)
{
	if (fullscreen && !c->isfullscreen) {
		c->isfullscreen = 1;
		updatenetstate(c);
		c->oldstate = c->isfloating;
		setdecor(c, 0);
		c->isfloating = 1;
		resizeclient(c, c->mon->mx, c->mon->my, c->mon->mw, c->mon->mh);
		XRaiseWindow(dpy, c->win);
	} else if (!fullscreen && c->isfullscreen){
		c->isfullscreen = 0;
		updatenetstate(c);
		c->isfloating = c->oldstate;
		setdecor(c, c->decor);
		c->x = c->oldx;
		c->y = c->oldy;
		c->w = c->oldw;
		c->h = c->oldh;
		resizeclient(c, c->x, c->y, c->w, c->h);
		stackwin(c);
		arrange(c->mon);
	}
}

void
setlayout(const Arg *arg)
{
	int wasfree = !selmon->lt[selmon->sellt]->arrange;
	Client *c;

	if (!arg || !arg->v || arg->v != selmon->lt[selmon->sellt])
		selmon->sellt ^= 1;
	if (arg && arg->v)
		selmon->lt[selmon->sellt] = (Layout *)arg->v;
	/* tiling overwrites the geometry: keep it on the way in, bring it back on the way out */
	for (c = selmon->clients; c; c = c->next) {
		if (c->isfloating || c->snap)
			continue;
		if (wasfree && selmon->lt[selmon->sellt]->arrange)
			savenormal(c);
		else if (!wasfree && !selmon->lt[selmon->sellt]->arrange)
			c->unsnap = c->rw > 0;
	}
	strncpy(selmon->ltsymbol, selmon->lt[selmon->sellt]->symbol, sizeof selmon->ltsymbol);
	if (selmon->sel)
		arrange(selmon);
	else
		drawbars();
}

void
settile50(const Arg *arg)
{
	(void)arg;
	selmon->nmaster = 1;
	selmon->mfact = 0.50;
	setlayout(&(Arg){.v = &layouts[0]});
}

/* arg > 1.0 will set mfact absolutely */
void
setmfact(const Arg *arg)
{
	float f;

	if (!arg || !selmon->lt[selmon->sellt]->arrange)
		return;
	f = arg->f < 1.0 ? arg->f + selmon->mfact : arg->f - 1.0;
	if (f < 0.05 || f > 0.95)
		return;
	selmon->mfact = f;
	arrange(selmon);
}

void
setstext(void)
{
	char *sep = strchr(rawstext, STATUSSEP);

	if (!sep)
		strncpy(stext, rawstext, sizeof stext - 1);
	else if (statushover)
		snprintf(stext, sizeof stext, "%.*s%s", (int)(sep - rawstext), rawstext, sep + 1);
	else
		strncpy(stext, sep + 1, sizeof stext - 1);
	stext[sizeof stext - 1] = '\0';
	statusdirty = 1;
}

void
setup(void)
{
	int i;
	XSetWindowAttributes wa;
	Atom utf8string;
	struct sigaction sa;

	/* do not transform children into zombies when they terminate */
	sigemptyset(&sa.sa_mask);
	sa.sa_flags = SA_NOCLDSTOP | SA_NOCLDWAIT | SA_RESTART;
	sa.sa_handler = SIG_IGN;
	sigaction(SIGCHLD, &sa, NULL);

	/* clean up any zombies (inherited from .xinitrc etc) immediately */
	while (waitpid(-1, NULL, WNOHANG) > 0);

	signal(SIGHUP, sighup);
	signal(SIGTERM, sigterm);

	/* init screen */
	screen = DefaultScreen(dpy);
	sw = DisplayWidth(dpy, screen);
	sh = DisplayHeight(dpy, screen);
	root = RootWindow(dpy, screen);
	drw = drw_create(dpy, screen, root, sw, sh);
	if (!drw_fontset_create(drw, fonts, LENGTH(fonts)))
		die("no fonts could be loaded.");
	lrpad = drw->fonts->h;
	bh = drw->fonts->h + barheightpx;
	setupw98(); /* before updategeom(): it is what places the taskbars */
	setupbarriers(); /* before updategeom(): it is what creates the barriers */
	updategeom();
	/* init atoms */
	utf8string = XInternAtom(dpy, "UTF8_STRING", False);
	dwmtags = XInternAtom(dpy, "_DWM_TAGS", False);
	dwmmons = XInternAtom(dpy, "_DWM_MONS", False);
	wmatom[WMProtocols] = XInternAtom(dpy, "WM_PROTOCOLS", False);
	wmatom[WMDelete] = XInternAtom(dpy, "WM_DELETE_WINDOW", False);
	wmatom[WMState] = XInternAtom(dpy, "WM_STATE", False);
	wmatom[WMTakeFocus] = XInternAtom(dpy, "WM_TAKE_FOCUS", False);
	wmatom[WMChangeState] = XInternAtom(dpy, "WM_CHANGE_STATE", False);
	netatom[NetActiveWindow] = XInternAtom(dpy, "_NET_ACTIVE_WINDOW", False);
	netatom[NetSupported] = XInternAtom(dpy, "_NET_SUPPORTED", False);
	netatom[NetWMName] = XInternAtom(dpy, "_NET_WM_NAME", False);
	netatom[NetWMState] = XInternAtom(dpy, "_NET_WM_STATE", False);
	netatom[NetWMCheck] = XInternAtom(dpy, "_NET_SUPPORTING_WM_CHECK", False);
	netatom[NetWMFullscreen] = XInternAtom(dpy, "_NET_WM_STATE_FULLSCREEN", False);
	netatom[NetWMWindowType] = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE", False);
	netatom[NetWMWindowTypeDialog] = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_DIALOG", False);
	netatom[NetClientList] = XInternAtom(dpy, "_NET_CLIENT_LIST", False);
	netatom[NetWMMaxV] = XInternAtom(dpy, "_NET_WM_STATE_MAXIMIZED_VERT", False);
	netatom[NetWMMaxH] = XInternAtom(dpy, "_NET_WM_STATE_MAXIMIZED_HORZ", False);
	netatom[NetWMHidden] = XInternAtom(dpy, "_NET_WM_STATE_HIDDEN", False);
	netatom[NetWMMoveResize] = XInternAtom(dpy, "_NET_WM_MOVERESIZE", False);
	netatom[NetFrameExtents] = XInternAtom(dpy, "_NET_FRAME_EXTENTS", False);
	netatom[NetWMWindowTypeSplash] = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_SPLASH", False);
	netatom[NetWMWindowTypeDock] = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_DOCK", False);
	netatom[NetWMWindowTypeNotification] = XInternAtom(dpy, "_NET_WM_WINDOW_TYPE_NOTIFICATION", False);
	/* init cursors */
	cursor[CurNormal] = drw_cur_create(drw, XC_left_ptr);
	cursor[CurResize] = drw_cur_create(drw, XC_sizing);
	cursor[CurMove] = drw_cur_create(drw, XC_fleur);
	/* init appearance */
	scheme = ecalloc(LENGTH(colors), sizeof(Clr *));
	for (i = 0; i < LENGTH(colors); i++)
		scheme[i] = drw_scm_create(drw, colors[i], 3);
	/* init bars */
	updatebars();
	updatestatus();
	/* supporting window for NetWMCheck */
	wmcheckwin = XCreateSimpleWindow(dpy, root, 0, 0, 1, 1, 0, 0, 0);
	XChangeProperty(dpy, wmcheckwin, netatom[NetWMCheck], XA_WINDOW, 32,
		PropModeReplace, (unsigned char *) &wmcheckwin, 1);
	XChangeProperty(dpy, wmcheckwin, netatom[NetWMName], utf8string, 8,
		PropModeReplace, (unsigned char *) "dwm", 3);
	XChangeProperty(dpy, root, netatom[NetWMCheck], XA_WINDOW, 32,
		PropModeReplace, (unsigned char *) &wmcheckwin, 1);
	/* EWMH support per view */
	XChangeProperty(dpy, root, netatom[NetSupported], XA_ATOM, 32,
		PropModeReplace, (unsigned char *) netatom, NetLast);
	XDeleteProperty(dpy, root, netatom[NetClientList]);
	/* select events */
	wa.cursor = cursor[CurNormal]->cursor;
	wa.event_mask = SubstructureRedirectMask|SubstructureNotifyMask
		|ButtonPressMask|PointerMotionMask|EnterWindowMask
		|LeaveWindowMask|StructureNotifyMask|PropertyChangeMask;
	XChangeWindowAttributes(dpy, root, CWEventMask|CWCursor, &wa);
	XSelectInput(dpy, root, wa.event_mask);
	grabkeys();
	focus(NULL);
}

void
seturgent(Client *c, int urg)
{
	XWMHints *wmh;

	c->isurgent = urg;
	taskdirty = 1;
	if (!(wmh = XGetWMHints(dpy, c->win)))
		return;
	wmh->flags = urg ? (wmh->flags | XUrgencyHint) : (wmh->flags & ~XUrgencyHint);
	XSetWMHints(dpy, c->win, wmh);
	XFree(wmh);
}

void
shiftview(const Arg *arg)
{
	Arg shifted;

	/* circular shift; view() masks with TAGMASK, so both ends wrap on their own */
	if (arg->i > 0)
		shifted.ui = (selmon->tagset[selmon->seltags] << arg->i)
			| (selmon->tagset[selmon->seltags] >> (LENGTH(tags) - arg->i));
	else
		shifted.ui = (selmon->tagset[selmon->seltags] >> -arg->i)
			| (selmon->tagset[selmon->seltags] << (LENGTH(tags) + arg->i));
	view(&shifted);
}

void
showhide(Client *c)
{
	if (!c)
		return;
	if (ISVISIBLE(c)) {
		/* show clients top down */
		XMoveWindow(dpy, c->win, c->x + c->fb, c->y + c->fb + c->th);
		if (c->th)
			XMoveWindow(dpy, c->frame, c->x, c->y);
		if (isfree(c) && !c->isfullscreen) {
			if (c->snap)
				applysnap(c);
			else if (c->unsnap)
				resizeclient(c, c->rx, c->ry, c->rw, c->rh);
			else
				resize(c, c->x, c->y, c->w, c->h, 0);
			c->unsnap = 0;
		}
		showhide(c->snext);
	} else {
		/* hide clients bottom up */
		showhide(c->snext);
		XMoveWindow(dpy, c->win, WIDTH(c) * -2, c->y);
		if (c->th)
			XMoveWindow(dpy, c->frame, WIDTH(c) * -2, c->y);
	}
}

void
sighup(int unused)
{
	Arg a = {.i = 1};
	quit(&a);
}

void
sigterm(int unused)
{
	Arg a = {.i = 0};
	quit(&a);
}

void
sigstatusbar(const Arg *arg)
{
	static pid_t statuspid = 0;
	char buf[32];
	FILE *fp;
	union sigval sv = {.sival_int = arg->i};

	if (!statussig)
		return;
	/* a wheel tick must not cost a fork, and a recycled pid must not get the signal */
	if (statuspid > 0) {
		snprintf(buf, sizeof buf, "/proc/%d/comm", statuspid);
		if ((fp = fopen(buf, "r"))) {
			int mine = fgets(buf, sizeof buf, fp) && !strcmp(buf, STATUSBAR "\n");
			fclose(fp);
			if (mine) {
				sigqueue(statuspid, SIGRTMIN + statussig, sv);
				return;
			}
		}
		statuspid = 0;
	}
	if (!(fp = popen("pidof -s " STATUSBAR, "r")))
		return;
	if (fgets(buf, sizeof buf, fp) && (statuspid = strtol(buf, NULL, 10)) > 0)
		sigqueue(statuspid, SIGRTMIN + statussig, sv);
	pclose(fp);
}

void
spawn(const Arg *arg)
{
	struct sigaction sa;

	if (arg->v == dmenucmd)
		dmenumon[0] = '0' + selmon->num;
	if (fork() == 0) {
		if (dpy)
			close(ConnectionNumber(dpy));
		setsid();

		sigemptyset(&sa.sa_mask);
		sa.sa_flags = 0;
		sa.sa_handler = SIG_DFL;
		sigaction(SIGCHLD, &sa, NULL);

		execvp(((char **)arg->v)[0], (char **)arg->v);
		die("dwm: execvp '%s' failed:", ((char **)arg->v)[0]);
	}
}

int
statussignal(int x)
{
	char *p, *seg = stext;
	char ctmp;
	int sig = 0;
	int xpos = selmon->ww - statuswidth(stext) - 2;

	for (p = stext; ; p++)
		if (*p == '\0' || ((unsigned char)*p >= 1 && (unsigned char)*p <= LENGTH(colors)) || ISSTATUSSIG(*p)) {
			ctmp = *p;
			*p = '\0';
			xpos += TEXTW(seg) - lrpad;
			*p = ctmp;
			if (x < xpos || !ctmp)
				return sig;
			if (ISSTATUSSIG(ctmp))
				sig = sig == (unsigned char)ctmp ? 0 : (unsigned char)ctmp;
			seg = p + 1;
		}
}

int
statuswidth(char *s)
{
	/* colour and signal bytes paint nothing, so they reserve no width */
	char *p, *seg = s;
	char ctmp;
	int w = 0;

	for (p = s; ; p++)
		if (*p == '\0' || ((unsigned char)*p >= 1 && (unsigned char)*p <= LENGTH(colors)) || ISSTATUSSIG(*p)) {
			ctmp = *p;
			*p = '\0';
			w += TEXTW(seg) - lrpad;
			*p = ctmp;
			if (!ctmp)
				return w;
			seg = p + 1;
		}
}

void
tag(const Arg *arg)
{
	if (selmon->sel && arg->ui & TAGMASK) {
		selmon->sel->tags = arg->ui & TAGMASK;
		focus(NULL);
		arrange(selmon);
	}
}

void
tagmon(const Arg *arg)
{
	if (!selmon->sel || !mons->next)
		return;
	sendmon(selmon->sel, dirtomon(arg->i));
}

void
tile(Monitor *m)
{
	unsigned int i, n, h, mw, my, ty;
	Client *c;

	for (n = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), n++);
	if (n == 0)
		return;

	if (n > m->nmaster)
		mw = m->nmaster ? m->ww * m->mfact : 0;
	else
		mw = m->ww;
	for (i = my = ty = 0, c = nexttiled(m->clients); c; c = nexttiled(c->next), i++)
		if (i < m->nmaster) {
			h = (m->wh - my) / (MIN(n, m->nmaster) - i);
			resize(c, m->wx, m->wy + my, mw - DECW(c), h - DECH(c), 0);
			if (my + HEIGHT(c) < m->wh)
				my += HEIGHT(c);
		} else {
			h = (m->wh - ty) / (n - i);
			resize(c, m->wx + mw, m->wy + ty, m->ww - mw - DECW(c), h - DECH(c), 0);
			if (ty + HEIGHT(c) < m->wh)
				ty += HEIGHT(c);
		}
}

void
togglebar(const Arg *arg)
{
	selmon->showbar = !selmon->showbar;
	updatebarpos(selmon);
	XMoveResizeWindow(dpy, selmon->barwin, selmon->wx, selmon->by, selmon->ww, bh);
	arrange(selmon);
}

void
togglefloating(const Arg *arg)
{
	if (!selmon->sel)
		return;
	if (selmon->sel->isfullscreen) /* no support for fullscreen windows */
		return;
	selmon->sel->isfloating = !selmon->sel->isfloating || selmon->sel->isfixed;
	if (selmon->sel->isfloating)
		resize(selmon->sel, selmon->sel->x, selmon->sel->y,
			selmon->sel->w, selmon->sel->h, 0);
	arrange(selmon);
}

void
toggletag(const Arg *arg)
{
	unsigned int newtags;

	if (!selmon->sel)
		return;
	newtags = selmon->sel->tags ^ (arg->ui & TAGMASK);
	if (newtags) {
		selmon->sel->tags = newtags;
		focus(NULL);
		arrange(selmon);
	}
}

void
toggleview(const Arg *arg)
{
	unsigned int newtagset = selmon->tagset[selmon->seltags] ^ (arg->ui & TAGMASK);

	if (newtagset) {
		selmon->tagset[selmon->seltags] = newtagset;
		focus(NULL);
		arrange(selmon);
	}
}

void
unfocus(Client *c, int setfocus)
{
	if (!c)
		return;
	c->dirty = taskdirty = 1;
	grabbuttons(c, 0);
	XSetWindowBorder(dpy, c->win, scheme[SchemeNorm][ColBorder].pixel);
	if (setfocus) {
		XSetInputFocus(dpy, root, RevertToPointerRoot, CurrentTime);
		XDeleteProperty(dpy, root, netatom[NetActiveWindow]);
	}
}

void
unmanage(Client *c, int destroyed)
{
	Monitor *m = c->mon;
	XWindowChanges wc;

	detach(c);
	detachstack(c);
	if (c->frame)
		XDestroyWindow(dpy, c->frame);
	if (c->cap)
		XFreePixmap(dpy, c->cap);
	if (!destroyed) {
		wc.border_width = c->oldbw;
		XGrabServer(dpy); /* avoid race conditions */
		XSetErrorHandler(xerrordummy);
		XSelectInput(dpy, c->win, NoEventMask);
		XConfigureWindow(dpy, c->win, CWBorderWidth, &wc); /* restore border */
		XUngrabButton(dpy, AnyButton, AnyModifier, c->win);
		setclientstate(c, WithdrawnState);
		XSync(dpy, False);
		XSetErrorHandler(xerror);
		XUngrabServer(dpy);
	}
	free(c);
	focus(NULL);
	updateclientlist();
	arrange(m);
}

void
unmapnotify(XEvent *e)
{
	Client *c;
	XUnmapEvent *ev = &e->xunmap;

	if ((c = wintoclient(ev->window))) {
		if (ev->send_event)
			setclientstate(c, WithdrawnState);
		else
			unmanage(c, 0);
	}
}

/* pointer barriers need XFixes 5; the release-on-MODKEY path needs XInput 2.3 */
void
setupbarriers(void)
{
	XIEventMask em;
	unsigned char mask[XIMaskLen(XI_LASTEVENT)] = { 0 };
	int major, minor, ev, err;

	/* both queries are in/out: the server may hand back an older version */
	if (XFixesQueryVersion(dpy, &major, &minor) != True || major < 5)
		return;
	major = 2; minor = 3;
	if (!XQueryExtension(dpy, "XInputExtension", &xi2opcode, &ev, &err)
	|| XIQueryVersion(dpy, &major, &minor) != Success
	|| major * 10 + minor < 23) {
		xi2opcode = 0; /* no XI_BarrierHit: no barriers, dwm runs unfenced */
		return;
	}
	XISetMask(mask, XI_BarrierHit);
	em.deviceid = XIAllMasterDevices;
	em.mask_len = sizeof mask;
	em.mask = mask;
	XISelectEvents(dpy, root, &em, 1);
}

/* Box each monitor in, minus the edges the screen border already blocks: a
 * barrier there would answer every corner flick with an XQueryPointer.
 * directions = 0 blocks both ways. Directional masks look tempting - each
 * edge only has to stop outward motion - but two monitors sharing an edge
 * put two collinear barriers there, Xorg picks one barrier per motion, and
 * for a diagonal it picks the one that lets the pointer through. Measured:
 * masks 2/8 and 7/13 both leak diagonals, 0/0 does not. */
void
updatebarriers(void)
{
	Monitor *m;
	int i, n = 0;

	for (i = 0; i < nbarriers; i++)
		XFixesDestroyPointerBarrier(dpy, barriers[i]);
	free(barriers);
	for (m = mons; m; m = m->next)
		n += 4;
	barriers = ecalloc(n, sizeof(PointerBarrier));
	for (m = mons, nbarriers = 0; m && xi2opcode; m = m->next) {
		if (m->mx > 0)
			barriers[nbarriers++] = XFixesCreatePointerBarrier(dpy, root,
				m->mx, m->my, m->mx, m->my + m->mh, 0, 0, NULL);
		if (m->mx + m->mw < sw)
			barriers[nbarriers++] = XFixesCreatePointerBarrier(dpy, root,
				m->mx + m->mw, m->my, m->mx + m->mw, m->my + m->mh, 0, 0, NULL);
		if (m->my > 0)
			barriers[nbarriers++] = XFixesCreatePointerBarrier(dpy, root,
				m->mx, m->my, m->mx + m->mw, m->my, 0, 0, NULL);
		if (m->my + m->mh < sh)
			barriers[nbarriers++] = XFixesCreatePointerBarrier(dpy, root,
				m->mx, m->my + m->mh, m->mx + m->mw, m->my + m->mh, 0, 0, NULL);
	}
}

void
updatebars(void)
{
	Monitor *m;
	XSetWindowAttributes wa = {
		.override_redirect = True,
		.background_pixmap = ParentRelative,
		.event_mask = ButtonPressMask|ExposureMask|PointerMotionMask|LeaveWindowMask
	};
	XClassHint ch = {"dwm", "dwm"};
	for (m = mons; m; m = m->next) {
		if (m->barwin)
			continue;
		m->barwin = XCreateWindow(dpy, root, m->wx, m->by, m->ww, bh, 0, DefaultDepth(dpy, screen),
				CopyFromParent, DefaultVisual(dpy, screen),
				CWOverrideRedirect|CWBackPixmap|CWEventMask, &wa);
		XDefineCursor(dpy, m->barwin, cursor[CurNormal]->cursor);
		XMapRaised(dpy, m->barwin);
		XSetClassHint(dpy, m->barwin, &ch);
		m->taskwin = XCreateWindow(dpy, root, m->wx, m->ty, m->ww, tbh, 0, DefaultDepth(dpy, screen),
				CopyFromParent, DefaultVisual(dpy, screen),
				CWOverrideRedirect|CWBackPixmap|CWEventMask, &wa);
		XDefineCursor(dpy, m->taskwin, cursor[CurNormal]->cursor);
		XMapRaised(dpy, m->taskwin);
		XSetClassHint(dpy, m->taskwin, &ch);
	}
}

void
updatebarpos(Monitor *m)
{
	m->wy = m->my;
	m->wh = m->mh - tbh; /* the taskbar has the bottom, a bar at the bottom sits on it */
	m->ty = m->my + m->mh - tbh;
	if (m->showbar) {
		m->wh -= bh;
		m->by = m->topbar ? m->wy : m->wy + m->wh;
		m->wy = m->topbar ? m->wy + bh : m->wy;
	} else
		m->by = -bh;
}

void
updateclientlist(void)
{
	Client *c;
	Monitor *m;

	XDeleteProperty(dpy, root, netatom[NetClientList]);
	for (m = mons; m; m = m->next)
		for (c = m->clients; c; c = c->next)
			XChangeProperty(dpy, root, netatom[NetClientList],
				XA_WINDOW, 32, PropModeAppend,
				(unsigned char *) &(c->win), 1);
}

int
updategeom(void)
{
	int dirty = 0;

#ifdef XINERAMA
	if (XineramaIsActive(dpy)) {
		int i, j, n, nn;
		Client *c;
		Monitor *m;
		XineramaScreenInfo *info = XineramaQueryScreens(dpy, &nn);
		XineramaScreenInfo *unique = NULL;

		for (n = 0, m = mons; m; m = m->next, n++);
		/* only consider unique geometries as separate screens */
		unique = ecalloc(nn, sizeof(XineramaScreenInfo));
		for (i = 0, j = 0; i < nn; i++)
			if (isuniquegeom(unique, j, &info[i]))
				memcpy(&unique[j++], &info[i], sizeof(XineramaScreenInfo));
		XFree(info);
		nn = j;

		/* new monitors if nn > n */
		for (i = n; i < nn; i++) {
			for (m = mons; m && m->next; m = m->next);
			if (m)
				m->next = createmon();
			else
				mons = createmon();
		}
		for (i = 0, m = mons; i < nn && m; m = m->next, i++)
			if (i >= n
			|| unique[i].x_org != m->mx || unique[i].y_org != m->my
			|| unique[i].width != m->mw || unique[i].height != m->mh)
			{
				dirty = 1;
				for (c = m->clients; c; c = c->next)
					shiftclient(c, unique[i].x_org - m->mx, unique[i].y_org - m->my);
				m->num = i;
				m->mx = m->wx = unique[i].x_org;
				m->my = m->wy = unique[i].y_org;
				m->mw = m->ww = unique[i].width;
				m->mh = m->wh = unique[i].height;
				updatebarpos(m);
			}
		/* removed monitors if n > nn */
		for (i = nn; i < n; i++) {
			dirty = 1;
			for (m = mons; m && m->next; m = m->next);
			while ((c = m->clients)) {
				m->clients = c->next;
				detachstack(c);
				shiftclient(c, mons->mx - m->mx, mons->my - m->my);
				c->mon = mons;
				attach(c);
				attachstack(c);
			}
			if (m == selmon)
				selmon = mons;
			cleanupmon(m);
		}
		free(unique);
	} else
#endif /* XINERAMA */
	{ /* default monitor setup */
		if (!mons)
			mons = createmon();
		if (mons->mw != sw || mons->mh != sh) {
			dirty = 1;
			mons->mw = mons->ww = sw;
			mons->mh = mons->wh = sh;
			updatebarpos(mons);
		}
	}
	if (dirty) {
		selmon = mons;
		selmon = wintomon(root);
		updatebarriers();
	}
	return dirty;
}

void
updatenumlockmask(void)
{
	unsigned int i, j;
	XModifierKeymap *modmap;

	numlockmask = 0;
	modmap = XGetModifierMapping(dpy);
	for (i = 0; i < 8; i++)
		for (j = 0; j < modmap->max_keypermod; j++)
			if (modmap->modifiermap[i * modmap->max_keypermod + j]
				== XKeysymToKeycode(dpy, XK_Num_Lock))
				numlockmask = (1 << i);
	XFreeModifiermap(modmap);
}

void
updatesizehints(Client *c)
{
	long msize;
	XSizeHints size;

	if (!XGetWMNormalHints(dpy, c->win, &size, &msize))
		/* size is uninitialized, ensure that size.flags aren't used */
		size.flags = PSize;
	if (size.flags & PBaseSize) {
		c->basew = size.base_width;
		c->baseh = size.base_height;
	} else if (size.flags & PMinSize) {
		c->basew = size.min_width;
		c->baseh = size.min_height;
	} else
		c->basew = c->baseh = 0;
	if (size.flags & PResizeInc) {
		c->incw = size.width_inc;
		c->inch = size.height_inc;
	} else
		c->incw = c->inch = 0;
	if (size.flags & PMaxSize) {
		c->maxw = size.max_width;
		c->maxh = size.max_height;
	} else
		c->maxw = c->maxh = 0;
	if (size.flags & PMinSize) {
		c->minw = size.min_width;
		c->minh = size.min_height;
	} else if (size.flags & PBaseSize) {
		c->minw = size.base_width;
		c->minh = size.base_height;
	} else
		c->minw = c->minh = 0;
	if (size.flags & PAspect) {
		c->mina = (float)size.min_aspect.y / size.min_aspect.x;
		c->maxa = (float)size.max_aspect.x / size.max_aspect.y;
	} else
		c->maxa = c->mina = 0.0;
	c->isfixed = (c->maxw && c->maxh && c->maxw == c->minw && c->maxh == c->minh);
	c->hintsvalid = 1;
}

void
updatestatus(void)
{
	if (!gettextprop(root, XA_WM_NAME, rawstext, sizeof(rawstext)))
		strcpy(rawstext, "dwm-"VERSION);
	setstext();
	drawbars();
}

void
updatetitle(Client *c)
{
	if (!gettextprop(c->win, netatom[NetWMName], c->name, sizeof c->name))
		gettextprop(c->win, XA_WM_NAME, c->name, sizeof c->name);
	if (c->name[0] == '\0') /* hack to mark broken clients */
		strcpy(c->name, broken);
}

void
updatewindowtype(Client *c)
{
	Atom state = getatomprop(c, netatom[NetWMState]);
	Atom wtype = getatomprop(c, netatom[NetWMWindowType]);

	if (state == netatom[NetWMFullscreen])
		setfullscreen(c, 1);
	if (wtype == netatom[NetWMWindowTypeDialog])
		c->isfloating = 1;
}

void
updatewmhints(Client *c)
{
	XWMHints *wmh;

	if ((wmh = XGetWMHints(dpy, c->win))) {
		if (c == selmon->sel && wmh->flags & XUrgencyHint) {
			wmh->flags &= ~XUrgencyHint;
			XSetWMHints(dpy, c->win, wmh);
		} else
			c->isurgent = (wmh->flags & XUrgencyHint) ? 1 : 0;
		taskdirty = 1;
		if (wmh->flags & InputHint)
			c->neverfocus = !wmh->input;
		else
			c->neverfocus = 0;
		XFree(wmh);
	}
}

void
view(const Arg *arg)
{
	if ((arg->ui & TAGMASK) == selmon->tagset[selmon->seltags])
		return;
	selmon->seltags ^= 1; /* toggle sel tagset */
	if (arg->ui & TAGMASK)
		selmon->tagset[selmon->seltags] = arg->ui & TAGMASK;
	focus(NULL);
	arrange(selmon);
}

Client *
wintoclient(Window w)
{
	Client *c;
	Monitor *m;

	for (m = mons; m; m = m->next)
		for (c = m->clients; c; c = c->next)
			if (c->win == w)
				return c;
	return NULL;
}

Monitor *
wintomon(Window w)
{
	int x, y;
	Client *c;
	Monitor *m;

	if (w == root && getrootptr(&x, &y))
		return recttomon(x, y, 1, 1);
	for (m = mons; m; m = m->next)
		if (w == m->barwin || w == m->taskwin)
			return m;
	if ((c = wintoclient(w)) || (c = frametoclient(w)))
		return c->mon;
	return selmon;
}

/* There's no way to check accesses to destroyed windows, thus those cases are
 * ignored (especially on UnmapNotify's). Other types of errors call Xlibs
 * default error handler, which may call exit. */
int
xerror(Display *dpy, XErrorEvent *ee)
{
	if (ee->error_code == BadWindow
	|| (ee->request_code == X_SetInputFocus && ee->error_code == BadMatch)
	|| (ee->request_code == X_PolyText8 && ee->error_code == BadDrawable)
	|| (ee->request_code == X_PolyFillRectangle && ee->error_code == BadDrawable)
	|| (ee->request_code == X_PolySegment && ee->error_code == BadDrawable)
	|| (ee->request_code == X_ConfigureWindow && ee->error_code == BadMatch)
	|| (ee->request_code == X_GrabButton && ee->error_code == BadAccess)
	|| (ee->request_code == X_GrabKey && ee->error_code == BadAccess)
	|| (ee->request_code == X_CopyArea && ee->error_code == BadDrawable)
	|| (ee->request_code == xi2opcode && ee->error_code == BadValue))
		return 0;
	fprintf(stderr, "dwm: fatal error: request code=%d, error code=%d\n",
		ee->request_code, ee->error_code);
	return xerrorxlib(dpy, ee); /* may call exit */
}

int
xerrordummy(Display *dpy, XErrorEvent *ee)
{
	return 0;
}

/* Startup Error handler to check if another window manager
 * is already running. */
int
xerrorstart(Display *dpy, XErrorEvent *ee)
{
	die("dwm: another window manager is already running");
	return -1;
}

void
zoom(const Arg *arg)
{
	Client *c = selmon->sel;

	if (!selmon->lt[selmon->sellt]->arrange || !c || c->isfloating)
		return;
	if (c == nexttiled(selmon->clients) && !(c = nexttiled(c->next)))
		return;
	pop(c);
}

#include "win98.c"

int
main(int argc, char *argv[])
{
	if (argc == 2 && !strcmp("-v", argv[1]))
		die("dwm-"VERSION);
	else if (argc != 1)
		die("usage: dwm [-v]");
	if (!setlocale(LC_CTYPE, "") || !XSupportsLocale())
		fputs("warning: no locale support\n", stderr);
	if (!(dpy = XOpenDisplay(NULL)))
		die("dwm: cannot open display");
	checkotherwm();
	setup();
#ifdef __OpenBSD__
	if (pledge("stdio rpath proc exec", NULL) == -1)
		die("pledge");
#endif /* __OpenBSD__ */
	restoring = 1;
	scan();
	restoring = 0;
	restoremons();
	run();
	if (restart) {
		savemons(); /* here, not in sighup(): Xlib calls inside a signal handler deadlock */
		execvp(argv[0], argv);
	}
	cleanup();
	XCloseDisplay(dpy);
	return EXIT_SUCCESS;
}
