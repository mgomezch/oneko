/*
 *      oneko  -  X11 猫
 */

#ifndef lint
static char rcsid[] = "$Header: /home/sun/unix/kato/xsam/oneko/oneko.c,v 1.5 90/10/19 21:25:16 kato Exp $";
#endif

#include "oneko.h"
#include "patchlevel.h"
#include "mind.h"
#include "toy.h"
#ifdef USE_WAYLAND
#include "wayland_backend.h"
#endif
/*
 *      グローバル変数
 */

char    *ClassName = "Oneko";           /* コマンド名称 */
char    *ProgramName;                   /* コマンド名称 */

Display *theDisplay;                    /* ディスプレイ構造体 */
int     theScreen;                      /* スクリーン番号 */
unsigned int    theDepth;               /* デプス */
Window  theRoot;                        /* ルートウィンドウのＩＤ */
Window  theWindow;                      /* 猫ウィンドウのＩＤ */
char    *WindowName = NULL;             /* 猫ウィンドウの名前 */
Window  theTarget = None;               /* 目標ウィンドウのＩＤ */
char    *TargetName = NULL;             /* 目標ウィンドウの名前 */
Cursor  theCursor;                      /* ねずみカーソル */

unsigned int    WindowWidth;            /* ルートウィンドウの幅 */
unsigned int    WindowHeight;           /* ルートウィンドウの高さ */

XColor  theForegroundColor;             /* 色 (フォアグラウンド) */
XColor  theBackgroundColor;             /* 色 (バックグラウンド) */

int Synchronous = False;
/* Types of animals */
#define BITMAPTYPES 6
typedef struct _AnimalDefaults {
  char *name;
  int speed, idle, bitmap_width, bitmap_height;
  long time;
  int off_x, off_y;
  char *cursor,*mask;
  int cursor_width,cursor_height,cursor_x_hot,cursor_y_hot;
} AnimalDefaultsData;

AnimalDefaultsData AnimalDefaultsDataTable[] = 
{
  { "neko", 13, 6, 32, 32, 125000L, 0, 0, mouse_cursor_bits,mouse_cursor_mask_bits,
      mouse_cursor_width,mouse_cursor_height, mouse_cursor_x_hot,mouse_cursor_y_hot },
  { "tora", 16, 6, 32, 32, 125000L, 0, 0, mouse_cursor_bits,mouse_cursor_mask_bits,
      mouse_cursor_width,mouse_cursor_height, mouse_cursor_x_hot,mouse_cursor_y_hot },
  { "dog" , 10, 6, 32, 32, 125000L, 0, 0, bone_cursor_bits,bone_cursor_mask_bits,
      bone_cursor_width,bone_cursor_height, bone_cursor_x_hot,bone_cursor_y_hot },
  { "bsd_daemon" , 16, 6, 32, 32, 300000L, 22, 20, bsd_cursor_bits,bsd_cursor_mask_bits,
      bsd_cursor_width,bsd_cursor_height, bsd_cursor_x_hot,bsd_cursor_y_hot },
  { "sakura" , 13, 6, 32, 32, 125000L, 0, 0, card_cursor_bits,card_cursor_mask_bits,
      card_cursor_width,card_cursor_height, card_cursor_x_hot,card_cursor_y_hot },
  { "tomoyo" , 10, 6, 32, 32, 125000L, 32, 32, petal_cursor_bits,petal_cursor_mask_bits,
      petal_cursor_width,petal_cursor_height, petal_cursor_x_hot,petal_cursor_y_hot },
};

/*
 *      いろいろな初期設定 (オプション、リソースで変えられるよ)
 */

                                        /* Resource:    */
char    *Foreground = NULL;             /*   foreground */
char    *Background = NULL;             /*   background */
long    IntervalTime = 0L;              /*   time       */
double  NekoSpeed = (double)0;          /*   speed      */
int     ScaleFactor = NOTDEFINED;       /*   scale      */
int     IdleSpace = 0;                  /*   idle       */
int     MinDistance = 0;                /*   min chase stop distance */
int     MaxDistance = 0;                /*   max chase distance (0=off) */
#define MAX_DIST_OFF       0
#define MAX_DIST_COMFORT   1
#define MAX_DIST_ATTENTION 2
#define MAX_DIST_LEASH     3
int     MaxDistanceMode = MAX_DIST_OFF; /*   max distance behavior mode */
Bool    PersistentSleep = False;        /*   only wake from sleep on cursor touch */
#define MOVE_INTENT_IDLE    0
#define MOVE_INTENT_CHASING 1
#define MOVE_INTENT_FLEEING 2
int     MoveIntent = MOVE_INTENT_IDLE;
Bool    TranslucencyEnabled = True;        /* default-on translucency */
int     BaseTranslucency = 25;             /* 0..100 (% translucent) */
Bool    CloseTranslucencyEnabled = True;   /* optional close-range max translucency */
int     MaxTranslucency = 80;              /* 0..100 (% translucent when close) */
int     CloseRange = 120;                  /* px: full max translucency within this range */
Bool    FadeStartEnabled = True;           /* optional smooth sigmoid ramp range */
int     FadeStartRange = 360;              /* px: sigmoid ramp begins here */
unsigned char CurrentAlpha = 255;
unsigned char LastAppliedX11Alpha = 255;
Bool    WanderEnabled = True;              /* periodically wake from sleep and stroll */
int     WanderMinSec = 30;                 /* min sleep seconds before wandering */
int     WanderMaxSec = 90;                 /* max sleep seconds before wandering */
int     WanderRadius = 450;                /* max stroll radius in px (0 = whole screen) */
Bool    Wandering = False;                 /* currently strolling to a wander target */
int     WanderTargetX = 0;
int     WanderTargetY = 0;
long long NextWanderUsec = 0;
Bool    ZoomiesEnabled = True;             /* periodic vigorous zoomies bursts */
int     ZoomiesMinSec = 900;               /* min seconds between zoomies (15 min) */
int     ZoomiesMaxSec = 2700;              /* max seconds between zoomies (45 min) */
int     ZoomiesDurationSec = 15;           /* duration of each zoomies burst (sec) */
Bool    ZoomiesActive = False;
long long NextZoomiesUsec = 0;
long long ZoomiesEndUsec = 0;
Bool    ZoomiesHasTarget = False;
int     ZoomiesTargetX = 0;
int     ZoomiesTargetY = 0;
int     ZoomiesPawTicksLeft = 0;
MindState CatMind;
MindDirective CurrentMindDir;
Bool    PendingWindowNovelty = False;
Bool    PendingMindTouch = False;
ToyState CatToy;
long long LastToyUpdateUsec = 0;
long long LastPointerUsec = 0;
long long LastAlertUsec = 0;
long long LastMindUpdateUsec = 0;
int     NekoMoyou = NOTDEFINED;         /*   tora       */
int     NoShape = NOTDEFINED;           /*   noshape    */
int     ReverseVideo = NOTDEFINED;      /*   reverse    */
int     ToWindow = NOTDEFINED;          /*   towindow   */
int     ToFocus = NOTDEFINED;           /*   tofocus    */
int     ClickThrough = False;           /*   clickthrough */
int     NoCursor = False;               /*   nocursor   */
int     HideOnFullscreen = False;       /*   hide on fullscreen */
int     HideAnyMonitor = False;         /*   hide if any monitor is fullscreen */
int     ManualHidden = False;           /*   manual hide state */
int     IsHidden = False;               /*   actual mapped/unmapped hide state */
int     ForceBackend = 0;               /*   0=auto, 1=wayland, 2=x11 */
Bool    UseWayland = False;             /*   active backend */
char    *ControlSocketPath = NULL;      /*   unix control socket path */
int     XOffset=0,YOffset=0;            /* X and Y offsets for cat from mouse
                                           pointer. */

int     DeskMinX = 0;
int     DeskMinY = 0;
int     DeskMaxX = 0;
int     DeskMaxY = 0;

Bool    ExternalPointerValid = False;
int     ExternalPointerX = 0;
int     ExternalPointerY = 0;

Bool    ExternalFocusValid = False;
int     ExternalFocusX = 0;
int     ExternalFocusY = 0;
int     ExternalFocusW = 0;
int     ExternalFocusH = 0;

/*
 *      XRandR monitor tracking, fullscreen state, and control socket
 */

#define MAX_MONITORS        32
#define MAX_FS_OUTPUTS      32
#define MAX_CONTROL_CLIENTS 8
#define CONTROL_BUF_SIZE    1024

typedef struct {
    char name[128];
    int x, y, width, height;
} MonitorRect;

MonitorRect Monitors[MAX_MONITORS];
int         NumMonitors = 0;
Bool        HasRandr = False;
int         RandrEventBase = 0;
int         RandrErrorBase = 0;

Bool        ExternalFullscreenSource = False;
char        FullscreenOutputs[MAX_FS_OUTPUTS][128];
int         NumFullscreenOutputs = 0;

Atom        AtomNetClientList = None;
Atom        AtomNetWmState = None;
Atom        AtomNetWmStateFullscreen = None;
Atom        AtomNetWmWindowOpacity = None;
Bool        CheckingEwmh = False;

int         ControlListenFd = -1;
typedef struct {
    int fd;
    char buf[CONTROL_BUF_SIZE];
    size_t len;
} ControlClient;
ControlClient ControlClients[MAX_CONTROL_CLIENTS];

static volatile sig_atomic_t GotQuitSignal = 0;
static volatile sig_atomic_t PendingHideSignal = 0; /* 1=hide, 2=show */
/*
 *      いろいろな状態変数
 */

Bool    DontMapped = True;

int     NekoTickCount;          /* 猫動作カウンタ */
int     NekoStateCount;         /* 猫同一状態カウンタ */
int     NekoState;              /* 猫の状態 */

int     MouseX;                 /* マウスＸ座標 */
int     MouseY;                 /* マウスＹ座標 */

int     PrevMouseX = 0;         /* 直前のマウスＸ座標 */
int     PrevMouseY = 0;         /* 直前のマウスＹ座標 */
Window  PrevTarget = None;      /* 直前の目標ウィンドウのＩＤ */

int     RawMouseX = 0;
int     RawMouseY = 0;
int     PrevRawMouseX = 0;
int     PrevRawMouseY = 0;
Bool    HaveRawMouse = False;
Bool    PendingSleepTouch = False;
double  LastTargetDistance = 0.0;
double  PrevTargetDistance = 0.0;

int     NekoX;                  /* 猫Ｘ座標 */
int     NekoY;                  /* 猫Ｙ座標 */

int     NekoMoveDx;             /* 猫移動距離Ｘ */
int     NekoMoveDy;             /* 猫移動距離Ｙ */

int     NekoLastX;              /* 猫最終描画Ｘ座標 */
int     NekoLastY;              /* 猫最終描画Ｙ座標 */
GC      NekoLastGC;             /* 猫最終描画 GC */
/* Variables used to set how quickly the program will chose to raise itself. */
/* Look at Interval(), Handle Visiblility Notify Event */
#define DEFAULT_RAISE_WAIT 16  /* About 2 seconds with default interval */
int     RaiseWindowDelay=0;
/*
 *      その他
 */

double  SinPiPer8Times3;        /* sin(３π／８) */
double  SinPiPer8;              /* sin(π／８) */

Pixmap  Mati2Xbm, Jare2Xbm, Kaki1Xbm, Kaki2Xbm, Mati3Xbm, Sleep1Xbm, Sleep2Xbm;
Pixmap  Mati2Msk, Jare2Msk, Kaki1Msk, Kaki2Msk, Mati3Msk, Sleep1Msk, Sleep2Msk;

Pixmap  AwakeXbm, AwakeMsk;

Pixmap  Up1Xbm, Up2Xbm, Down1Xbm, Down2Xbm, Left1Xbm, Left2Xbm;
Pixmap  Up1Msk, Up2Msk, Down1Msk, Down2Msk, Left1Msk, Left2Msk;
Pixmap  Right1Xbm, Right2Xbm, UpLeft1Xbm, UpLeft2Xbm, UpRight1Xbm;
Pixmap  Right1Msk, Right2Msk, UpLeft1Msk, UpLeft2Msk, UpRight1Msk;
Pixmap  UpRight2Xbm, DownLeft1Xbm, DownLeft2Xbm, DownRight1Xbm, DownRight2Xbm;
Pixmap  UpRight2Msk, DownLeft1Msk, DownLeft2Msk, DownRight1Msk, DownRight2Msk;

Pixmap  UpTogi1Xbm, UpTogi2Xbm, DownTogi1Xbm, DownTogi2Xbm, LeftTogi1Xbm;
Pixmap  UpTogi1Msk, UpTogi2Msk, DownTogi1Msk, DownTogi2Msk, LeftTogi1Msk;
Pixmap  LeftTogi2Xbm, RightTogi1Xbm, RightTogi2Xbm;
Pixmap  LeftTogi2Msk, RightTogi1Msk, RightTogi2Msk;

GC      Mati2GC;

GC      Jare2GC, Kaki1GC, Kaki2GC, Mati3GC, Sleep1GC, Sleep2GC;

GC      AwakeGC;

GC      Up1GC, Up2GC, Down1GC, Down2GC, Left1GC, Left2GC, Right1GC, Right2GC;
GC      UpLeft1GC, UpLeft2GC, UpRight1GC, UpRight2GC, DownLeft1GC, DownLeft2GC;
GC      DownRight1GC, DownRight2GC;

GC      UpTogi1GC, UpTogi2GC, DownTogi1GC, DownTogi2GC, LeftTogi1GC;
GC      LeftTogi2GC, RightTogi1GC, RightTogi2GC;


typedef struct {
    GC          *GCCreatePtr;
    Pixmap      *BitmapCreatePtr;
    char        *PixelPattern[BITMAPTYPES];
    Pixmap      *BitmapMasksPtr;
    char        *MaskPattern[BITMAPTYPES];
} BitmapGCData;

BitmapGCData    BitmapGCDataTable[] =
{
    { &Mati2GC, &Mati2Xbm,  mati2_bits, mati2_tora_bits, mati2_dog_bits, mati2_bsd_bits, mati2_sakura_bits, mati2_tomoyo_bits,
      &Mati2Msk, mati2_mask_bits, mati2_mask_bits, mati2_dog_mask_bits, mati2_bsd_mask_bits, mati2_sakura_mask_bits, mati2_tomoyo_mask_bits },
    { &Jare2GC, &Jare2Xbm,  jare2_bits, jare2_tora_bits, jare2_dog_bits, jare2_bsd_bits, jare2_sakura_bits, jare2_tomoyo_bits,
      &Jare2Msk, jare2_mask_bits, jare2_mask_bits, jare2_dog_mask_bits, jare2_bsd_mask_bits, jare2_sakura_mask_bits, jare2_tomoyo_mask_bits },
    { &Kaki1GC, &Kaki1Xbm,  kaki1_bits, kaki1_tora_bits, kaki1_dog_bits, kaki1_bsd_bits, kaki1_sakura_bits, kaki1_tomoyo_bits,
      &Kaki1Msk, kaki1_mask_bits, kaki1_mask_bits, kaki1_dog_mask_bits, kaki1_bsd_mask_bits, kaki1_sakura_mask_bits, kaki1_tomoyo_mask_bits },
    { &Kaki2GC, &Kaki2Xbm,  kaki2_bits, kaki2_tora_bits, kaki2_dog_bits, kaki2_bsd_bits, kaki2_sakura_bits, kaki2_tomoyo_bits,
      &Kaki2Msk, kaki2_mask_bits, kaki2_mask_bits, kaki2_dog_mask_bits, kaki2_bsd_mask_bits, kaki2_sakura_mask_bits, kaki2_tomoyo_mask_bits },
    { &Mati3GC, &Mati3Xbm,  mati3_bits, mati3_tora_bits, mati3_dog_bits, mati3_bsd_bits, mati3_sakura_bits, mati3_tomoyo_bits,
      &Mati3Msk, mati3_mask_bits, mati3_mask_bits, mati3_dog_mask_bits, mati3_bsd_mask_bits, mati3_sakura_mask_bits, mati3_tomoyo_mask_bits },
    { &Sleep1GC, &Sleep1Xbm,  sleep1_bits, sleep1_tora_bits, sleep1_dog_bits, sleep1_bsd_bits, sleep1_sakura_bits, sleep1_tomoyo_bits,
      &Sleep1Msk, sleep1_mask_bits, sleep1_mask_bits, sleep1_dog_mask_bits, sleep1_bsd_mask_bits, sleep1_sakura_mask_bits, sleep1_tomoyo_mask_bits },
    { &Sleep2GC, &Sleep2Xbm,  sleep2_bits, sleep2_tora_bits, sleep2_dog_bits, sleep2_bsd_bits, sleep2_sakura_bits, sleep2_tomoyo_bits,
      &Sleep2Msk, sleep2_mask_bits, sleep2_mask_bits, sleep2_dog_mask_bits, sleep2_bsd_mask_bits, sleep2_sakura_mask_bits, sleep2_tomoyo_mask_bits },
    { &AwakeGC, &AwakeXbm,  awake_bits, awake_tora_bits, awake_dog_bits, awake_bsd_bits, awake_sakura_bits, awake_tomoyo_bits,
      &AwakeMsk, awake_mask_bits, awake_mask_bits, awake_dog_mask_bits, awake_bsd_mask_bits, awake_sakura_mask_bits, awake_tomoyo_mask_bits },
    { &Up1GC, &Up1Xbm,  up1_bits, up1_tora_bits, up1_dog_bits, up1_bsd_bits, up1_sakura_bits, up1_tomoyo_bits,
      &Up1Msk, up1_mask_bits, up1_mask_bits, up1_dog_mask_bits, up1_bsd_mask_bits, up1_sakura_mask_bits, up1_tomoyo_mask_bits },
    { &Up2GC, &Up2Xbm,  up2_bits, up2_tora_bits, up2_dog_bits, up2_bsd_bits, up2_sakura_bits, up2_tomoyo_bits,
      &Up2Msk, up2_mask_bits, up2_mask_bits, up2_dog_mask_bits, up2_bsd_mask_bits, up2_sakura_mask_bits, up2_tomoyo_mask_bits },
    { &Down1GC, &Down1Xbm,  down1_bits, down1_tora_bits, down1_dog_bits, down1_bsd_bits, down1_sakura_bits, down1_tomoyo_bits,
      &Down1Msk, down1_mask_bits, down1_mask_bits, down1_dog_mask_bits, down1_bsd_mask_bits, down1_sakura_mask_bits, down1_tomoyo_mask_bits },
    { &Down2GC, &Down2Xbm,  down2_bits, down2_tora_bits, down2_dog_bits, down2_bsd_bits, down2_sakura_bits, down2_tomoyo_bits,
      &Down2Msk, down2_mask_bits, down2_mask_bits, down2_dog_mask_bits, down2_bsd_mask_bits, down2_sakura_mask_bits, down2_tomoyo_mask_bits },
    { &Left1GC, &Left1Xbm,  left1_bits, left1_tora_bits, left1_dog_bits, left1_bsd_bits, left1_sakura_bits, left1_tomoyo_bits,
      &Left1Msk, left1_mask_bits, left1_mask_bits, left1_dog_mask_bits, left1_bsd_mask_bits, left1_sakura_mask_bits, left1_tomoyo_mask_bits },
    { &Left2GC, &Left2Xbm,  left2_bits, left2_tora_bits, left2_dog_bits, left2_bsd_bits, left2_sakura_bits, left2_tomoyo_bits,
      &Left2Msk, left2_mask_bits, left2_mask_bits, left2_dog_mask_bits, left2_bsd_mask_bits, left2_sakura_mask_bits, left2_tomoyo_mask_bits },
    { &Right1GC, &Right1Xbm,  right1_bits, right1_tora_bits, right1_dog_bits, right1_bsd_bits, right1_sakura_bits, right1_tomoyo_bits,
      &Right1Msk, right1_mask_bits, right1_mask_bits,right1_dog_mask_bits, right1_bsd_mask_bits, right1_sakura_mask_bits, right1_tomoyo_mask_bits },
    { &Right2GC, &Right2Xbm,  right2_bits, right2_tora_bits, right2_dog_bits, right2_bsd_bits, right2_sakura_bits, right2_tomoyo_bits,
      &Right2Msk, right2_mask_bits, right2_mask_bits, right2_dog_mask_bits, right2_bsd_mask_bits, right2_sakura_mask_bits, right2_tomoyo_mask_bits },
    { &UpLeft1GC, &UpLeft1Xbm,  upleft1_bits, upleft1_tora_bits, upleft1_dog_bits, upleft1_bsd_bits, upleft1_sakura_bits, upleft1_tomoyo_bits,
      &UpLeft1Msk, upleft1_mask_bits, upleft1_mask_bits, upleft1_dog_mask_bits, upleft1_bsd_mask_bits, upleft1_sakura_mask_bits, upleft1_tomoyo_mask_bits },
    { &UpLeft2GC, &UpLeft2Xbm,  upleft2_bits, upleft2_tora_bits, upleft2_dog_bits, upleft2_bsd_bits, upleft2_sakura_bits, upleft2_tomoyo_bits,
      &UpLeft2Msk, upleft2_mask_bits, upleft2_mask_bits,upleft2_dog_mask_bits, upleft2_bsd_mask_bits, upleft2_sakura_mask_bits, upleft2_tomoyo_mask_bits },
    { &UpRight1GC, &UpRight1Xbm,  upright1_bits, upright1_tora_bits, upright1_dog_bits, upright1_bsd_bits, upright1_sakura_bits, upright1_tomoyo_bits,
      &UpRight1Msk, upright1_mask_bits, upright1_mask_bits,upright1_dog_mask_bits, upright1_bsd_mask_bits, upright1_sakura_mask_bits, upright1_tomoyo_mask_bits },
    { &UpRight2GC, &UpRight2Xbm,  upright2_bits, upright2_tora_bits, upright2_dog_bits, upright2_bsd_bits, upright2_sakura_bits, upright2_tomoyo_bits,
      &UpRight2Msk, upright2_mask_bits, upright2_mask_bits,upright2_dog_mask_bits, upright2_bsd_mask_bits, upright2_sakura_mask_bits, upright2_tomoyo_mask_bits },
    { &DownLeft1GC, &DownLeft1Xbm,  dwleft1_bits, dwleft1_tora_bits, dwleft1_dog_bits, dwleft1_bsd_bits, dwleft1_sakura_bits, dwleft1_tomoyo_bits,
      &DownLeft1Msk, dwleft1_mask_bits, dwleft1_mask_bits, dwleft1_dog_mask_bits, dwleft1_bsd_mask_bits, dwleft1_sakura_mask_bits, dwleft1_tomoyo_mask_bits },
    { &DownLeft2GC, &DownLeft2Xbm,  dwleft2_bits, dwleft2_tora_bits, dwleft2_dog_bits, dwleft2_bsd_bits, dwleft2_sakura_bits, dwleft2_tomoyo_bits,
      &DownLeft2Msk, dwleft2_mask_bits, dwleft2_mask_bits, dwleft2_dog_mask_bits, dwleft2_bsd_mask_bits, dwleft2_sakura_mask_bits, dwleft2_tomoyo_mask_bits },
    { &DownRight1GC, &DownRight1Xbm,  dwright1_bits, dwright1_tora_bits, dwright1_dog_bits, dwright1_bsd_bits, dwright1_sakura_bits, dwright1_tomoyo_bits,
      &DownRight1Msk, dwright1_mask_bits, dwright1_mask_bits, dwright1_dog_mask_bits, dwright1_bsd_mask_bits, dwright1_sakura_mask_bits, dwright1_tomoyo_mask_bits },
    { &DownRight2GC, &DownRight2Xbm,  dwright2_bits, dwright2_tora_bits, dwright2_dog_bits, dwright2_bsd_bits, dwright2_sakura_bits, dwright2_tomoyo_bits,
      &DownRight2Msk, dwright2_mask_bits, dwright2_mask_bits, dwright2_dog_mask_bits, dwright2_bsd_mask_bits, dwright2_sakura_mask_bits, dwright2_tomoyo_mask_bits },
    { &UpTogi1GC, &UpTogi1Xbm,  utogi1_bits, utogi1_tora_bits, utogi1_dog_bits, utogi1_bsd_bits, utogi1_sakura_bits, utogi1_tomoyo_bits,
      &UpTogi1Msk, utogi1_mask_bits, utogi1_mask_bits, utogi1_dog_mask_bits, utogi1_bsd_mask_bits, utogi1_sakura_mask_bits, utogi1_tomoyo_mask_bits },
    { &UpTogi2GC, &UpTogi2Xbm,  utogi2_bits, utogi2_tora_bits, utogi2_dog_bits, utogi2_bsd_bits, utogi2_sakura_bits, utogi2_tomoyo_bits,
      &UpTogi2Msk, utogi2_mask_bits, utogi2_mask_bits, utogi2_dog_mask_bits, utogi2_bsd_mask_bits, utogi2_sakura_mask_bits, utogi2_tomoyo_mask_bits },
    { &DownTogi1GC, &DownTogi1Xbm,  dtogi1_bits, dtogi1_tora_bits, dtogi1_dog_bits, dtogi1_bsd_bits, dtogi1_sakura_bits, dtogi1_tomoyo_bits,
      &DownTogi1Msk, dtogi1_mask_bits, dtogi1_mask_bits, dtogi1_dog_mask_bits, dtogi1_bsd_mask_bits, dtogi1_sakura_mask_bits, dtogi1_tomoyo_mask_bits },
    { &DownTogi2GC, &DownTogi2Xbm,  dtogi2_bits, dtogi2_tora_bits, dtogi2_dog_bits, dtogi2_bsd_bits, dtogi2_sakura_bits, dtogi2_tomoyo_bits,
      &DownTogi2Msk, dtogi2_mask_bits, dtogi2_mask_bits, dtogi2_dog_mask_bits, dtogi2_bsd_mask_bits, dtogi2_sakura_mask_bits, dtogi2_tomoyo_mask_bits },
    { &LeftTogi1GC, &LeftTogi1Xbm,  ltogi1_bits, ltogi1_tora_bits, ltogi1_dog_bits, ltogi1_bsd_bits, ltogi1_sakura_bits, ltogi1_tomoyo_bits,
      &LeftTogi1Msk, ltogi1_mask_bits, ltogi1_mask_bits,ltogi1_dog_mask_bits, ltogi1_bsd_mask_bits, ltogi1_sakura_mask_bits, ltogi1_tomoyo_mask_bits },
    { &LeftTogi2GC, &LeftTogi2Xbm,  ltogi2_bits, ltogi2_tora_bits, ltogi2_dog_bits, ltogi2_bsd_bits, ltogi2_sakura_bits, ltogi2_tomoyo_bits,
      &LeftTogi2Msk, ltogi2_mask_bits, ltogi2_mask_bits,ltogi2_dog_mask_bits, ltogi2_bsd_mask_bits, ltogi2_sakura_mask_bits, ltogi2_tomoyo_mask_bits },
    { &RightTogi1GC, &RightTogi1Xbm,  rtogi1_bits, rtogi1_tora_bits, rtogi1_dog_bits, rtogi1_bsd_bits, rtogi1_sakura_bits, rtogi1_tomoyo_bits,
      &RightTogi1Msk, rtogi1_mask_bits, rtogi1_mask_bits,rtogi1_dog_mask_bits, rtogi1_bsd_mask_bits, rtogi1_sakura_mask_bits, rtogi1_tomoyo_mask_bits },
    { &RightTogi2GC, &RightTogi2Xbm,  rtogi2_bits, rtogi2_tora_bits, rtogi2_dog_bits, rtogi2_bsd_bits, rtogi2_sakura_bits, rtogi2_tomoyo_bits,
      &RightTogi2Msk, rtogi2_mask_bits, rtogi2_mask_bits,rtogi2_dog_mask_bits, rtogi2_bsd_mask_bits, rtogi2_sakura_mask_bits, rtogi2_tomoyo_mask_bits },
    { NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL }
};

typedef struct {
    GC          *TickGCPtr;
    Pixmap      *TickMaskPtr;
} Animation;

Animation       AnimationPattern[][2] =
{
  { { &Mati2GC, &Mati2Msk },
    { &Mati2GC, &Mati2Msk } },          /* NekoState == NEKO_STOP */
  { { &Jare2GC, &Jare2Msk },
    { &Mati2GC, &Mati2Msk } },          /* NekoState == NEKO_JARE */
  { { &Kaki1GC, &Kaki1Msk },
    { &Kaki2GC, &Kaki2Msk } },          /* NekoState == NEKO_KAKI */
  { { &Mati3GC, &Mati3Msk },
    { &Mati3GC, &Mati3Msk } },          /* NekoState == NEKO_AKUBI */
  { { &Sleep1GC, &Sleep1Msk },
    { &Sleep2GC, &Sleep2Msk } },                /* NekoState == NEKO_SLEEP */
  { { &AwakeGC, &AwakeMsk },
    { &AwakeGC, &AwakeMsk } },          /* NekoState == NEKO_AWAKE */
  { { &Up1GC, &Up1Msk },
    { &Up2GC, &Up2Msk } },              /* NekoState == NEKO_U_MOVE */
  { { &Down1GC, &Down1Msk },
    { &Down2GC, &Down2Msk } },          /* NekoState == NEKO_D_MOVE */
  { { &Left1GC, &Left1Msk },
    { &Left2GC, &Left2Msk } },          /* NekoState == NEKO_L_MOVE */
  { { &Right1GC, &Right1Msk },
    { &Right2GC, &Right2Msk } },                /* NekoState == NEKO_R_MOVE */
  { { &UpLeft1GC, &UpLeft1Msk },
    { &UpLeft2GC, &UpLeft2Msk } },      /* NekoState == NEKO_UL_MOVE */
  { { &UpRight1GC, &UpRight1Msk },
    { &UpRight2GC, &UpRight2Msk } },    /* NekoState == NEKO_UR_MOVE */
  { { &DownLeft1GC, &DownLeft1Msk },
    { &DownLeft2GC, &DownLeft2Msk } },  /* NekoState == NEKO_DL_MOVE */
  { { &DownRight1GC, &DownRight1Msk },
    { &DownRight2GC, &DownRight2Msk } },        /* NekoState == NEKO_DR_MOVE */
  { { &UpTogi1GC, &UpTogi1Msk },
    { &UpTogi2GC, &UpTogi2Msk } },      /* NekoState == NEKO_U_TOGI */
  { { &DownTogi1GC, &DownTogi1Msk },
    { &DownTogi2GC, &DownTogi2Msk } },  /* NekoState == NEKO_D_TOGI */
  { { &LeftTogi1GC, &LeftTogi1Msk },
    { &LeftTogi2GC, &LeftTogi2Msk } },  /* NekoState == NEKO_L_TOGI */
  { { &RightTogi1GC, &RightTogi1Msk },
    { &RightTogi2GC, &RightTogi2Msk } },        /* NekoState == NEKO_R_TOGI */
};

static void HandleQuitSignal(int sig);
static void HandleHideSignal(int sig);
static void RefreshMonitors(void);
static void UpdateHiddenState(void);
static Bool ShouldBeHidden(void);
static Bool CanSleepCompletelyWhileHidden(void);
static void InitControlSocket(void);
static void CloseControlSocket(void);
static void ProcessControlEvents(struct pollfd *pfds, int baseIdx, int nclients);

/*
 *      Nearest-neighbor integer scaling for 1-bit XBM bitmaps (LSB-first).
 *      Returns a freshly calloc()'d copy which the caller must free().
 */

char*
ScaleBitmap(char* inputBitmap)
{
    int scaledBitmapWidth = BITMAP_WIDTH * ScaleFactor;
    int scaledBitmapHeight = BITMAP_HEIGHT * ScaleFactor;
    int dstRowBytes = scaledBitmapWidth / 8;
    int scaledBitmapSize = dstRowBytes * scaledBitmapHeight;
    unsigned char* result = calloc((size_t)scaledBitmapSize, 1);

    if (result == NULL) {
        fprintf(stderr, "%s: Out of memory scaling bitmap.\n", ProgramName);
        exit(1);
    }

    for (int srcY = 0; srcY < BITMAP_HEIGHT; srcY++) {
        for (int srcX = 0; srcX < BITMAP_WIDTH; srcX++) {
            int srcByteOffset = (srcX / 8) + (srcY * (BITMAP_WIDTH / 8));
            int srcBitOffset = srcX % 8;
            if ((((unsigned char)inputBitmap[srcByteOffset]) >> srcBitOffset) & 0x01) {
                for (int ySub = 0; ySub < ScaleFactor; ySub++) {
                    int dstY = srcY * ScaleFactor + ySub;
                    for (int xSub = 0; xSub < ScaleFactor; xSub++) {
                        int dstX = srcX * ScaleFactor + xSub;
                        int dstByteOffset = (dstX / 8) + (dstY * dstRowBytes);
                        result[dstByteOffset] |= (unsigned char)(1u << (dstX % 8));
                    }
                }
            }
        }
    }

    return (char*)result;
}

/*
 *      ビットマップデータ・GC 初期化
 */

void
InitBitmapAndGCs()
{
    BitmapGCData        *BitmapGCDataTablePtr;
    XGCValues           theGCValues;

    theGCValues.function = GXcopy;
    theGCValues.foreground = theForegroundColor.pixel;
    theGCValues.background = theBackgroundColor.pixel;
    theGCValues.fill_style = FillTiled;
    theGCValues.ts_x_origin = 0;
    theGCValues.ts_y_origin = 0;

    for (BitmapGCDataTablePtr = BitmapGCDataTable;
         BitmapGCDataTablePtr->GCCreatePtr != NULL;
         BitmapGCDataTablePtr++) {

        char* scaledPixelPattern =
            ScaleBitmap(BitmapGCDataTablePtr->PixelPattern[NekoMoyou]);

        *(BitmapGCDataTablePtr->BitmapCreatePtr)
            = XCreatePixmapFromBitmapData(theDisplay, theRoot,
                scaledPixelPattern,
                BITMAP_WIDTH * ScaleFactor, BITMAP_HEIGHT * ScaleFactor,
                theForegroundColor.pixel,
                theBackgroundColor.pixel,
                DefaultDepth(theDisplay, theScreen));

        free(scaledPixelPattern);

        theGCValues.tile = *(BitmapGCDataTablePtr->BitmapCreatePtr);

        char* scaledMaskPattern =
            ScaleBitmap(BitmapGCDataTablePtr->MaskPattern[NekoMoyou]);

        *(BitmapGCDataTablePtr->BitmapMasksPtr)
            = XCreateBitmapFromData(theDisplay, theRoot,
                scaledMaskPattern,
                BITMAP_WIDTH * ScaleFactor, BITMAP_HEIGHT * ScaleFactor);

        free(scaledMaskPattern);

        *(BitmapGCDataTablePtr->GCCreatePtr)
            = XCreateGC(theDisplay, theWindow,
                GCFunction | GCForeground | GCBackground | GCTile |
                GCTileStipXOrigin | GCTileStipYOrigin | GCFillStyle,
                &theGCValues);
    }
}

/*
 *      リソース・データベースから必要なリソースを取り出す
 */

char    *
NekoGetDefault(resource)
char    *resource;
{
        char    *value;

        if (theDisplay == NULL) {
                return NULL;
        }
        if (value = XGetDefault(theDisplay, ProgramName, resource)) {
                return value;
        }
        if (value = XGetDefault(theDisplay, ClassName, resource)) {
                return value;
        }
        return NULL;
}

/*
 *      リソース・データベースからオプションを設定
 */

GetResources()
{
  char  *resource;
  int           num;
  int loop;
  if (Foreground == NULL) {
    if ((resource = NekoGetDefault("foreground")) != NULL) {
      Foreground = resource;
    }
  }

  if (Background == NULL) {
    if ((resource = NekoGetDefault("background")) != NULL) {
      Background = resource;
    }
  }

  if (IntervalTime == 0) {
    if ((resource = NekoGetDefault("time")) != NULL) {
      if (num = atoi(resource)) {
        IntervalTime = num;
      }
    }
  }

  if (NekoSpeed == (double)0) {
    if ((resource = NekoGetDefault("speed")) != NULL) {
      if (num = atoi(resource)) {
        NekoSpeed = (double)num;
      }
    }
  }

  if (ScaleFactor == NOTDEFINED) {
    if ((resource = NekoGetDefault("scale")) != NULL) {
      if (num = atoi(resource)) {
        ScaleFactor = num;
      }
    }
  }

  if (IdleSpace == 0) {
    if ((resource = NekoGetDefault("idle")) != NULL) {
      if (num = atoi(resource)) {
        IdleSpace = num;
      }
    }
  }

  if (NekoMoyou == NOTDEFINED) {
    for (loop=0;loop<BITMAPTYPES;loop++)
      if ((resource = NekoGetDefault(AnimalDefaultsDataTable[loop].name)) != NULL) {
        if (IsTrue(resource))
          NekoMoyou = loop;
      }
  }

  if (NoShape == NOTDEFINED) {
    if ((resource = NekoGetDefault("noshape")) != NULL) {
      NoShape = IsTrue(resource);
    }
  }

  if (ReverseVideo == NOTDEFINED) {
    if ((resource = NekoGetDefault("reverse")) != NULL) {
      ReverseVideo = IsTrue(resource);
    }
  }

  if (Foreground == NULL) {
    Foreground = DEFAULT_FOREGROUND;
  }
  if (Background == NULL) {
    Background = DEFAULT_BACKGROUND;
  }
  if (NekoMoyou == NOTDEFINED) {
    NekoMoyou = 0;
  }
  if (IntervalTime == 0) {
    IntervalTime = AnimalDefaultsDataTable[NekoMoyou].time;
  }
  if (ScaleFactor == NOTDEFINED || ScaleFactor < 1) {
    ScaleFactor = 1;
  } else if (ScaleFactor > 16) {
    ScaleFactor = 16;
  }
  if (NekoSpeed == (double)0) {
    NekoSpeed = (double)(AnimalDefaultsDataTable[NekoMoyou].speed)
      * ScaleFactor;
  }
  if (IdleSpace == 0) {
    IdleSpace = AnimalDefaultsDataTable[NekoMoyou].idle;
  }
  XOffset = XOffset + AnimalDefaultsDataTable[NekoMoyou].off_x * ScaleFactor;
  YOffset = YOffset + AnimalDefaultsDataTable[NekoMoyou].off_y * ScaleFactor;
  if (NoShape == NOTDEFINED) {
    NoShape = False;
  }
  if (ReverseVideo == NOTDEFINED) {
    ReverseVideo = False;
  }
  if (ToWindow == NOTDEFINED) {
    ToWindow = False;
  }
  if (ToFocus == NOTDEFINED) {
    ToFocus = False;
  }
}

/*
 *      ねずみ型カーソルを作る
 */

MakeMouseCursor()
{
    Pixmap                      theCursorSource;
    Pixmap                      theCursorMask;

    theCursorSource
        = XCreateBitmapFromData(theDisplay, theRoot,
                                AnimalDefaultsDataTable[NekoMoyou].cursor, 
                                AnimalDefaultsDataTable[NekoMoyou].cursor_width,
                                AnimalDefaultsDataTable[NekoMoyou].cursor_height);

    theCursorMask
        = XCreateBitmapFromData(theDisplay, theRoot,
                                AnimalDefaultsDataTable[NekoMoyou].mask,
                                AnimalDefaultsDataTable[NekoMoyou].cursor_width,
                                AnimalDefaultsDataTable[NekoMoyou].cursor_height);

    theCursor = XCreatePixmapCursor(theDisplay, theCursorSource, theCursorMask,
                                    &theBackgroundColor, &theForegroundColor,
                                    AnimalDefaultsDataTable[NekoMoyou].cursor_x_hot,
                                    AnimalDefaultsDataTable[NekoMoyou].cursor_y_hot);
    XFreePixmap(theDisplay,theCursorSource);
    XFreePixmap(theDisplay,theCursorMask);
}

/*
 *      色を初期設定する
 */

SetupColors()
{
    XColor      theExactColor;
    Colormap    theColormap;

    theColormap = DefaultColormap(theDisplay, theScreen);

    if (theDepth == 1) {
        Foreground = "black";
        Background = "white";
    }

    if (ReverseVideo == True) {
        char    *tmp;

        tmp = Foreground;
        Foreground = Background;
        Background = tmp;
    }

    if (!XAllocNamedColor(theDisplay, theColormap,
                Foreground, &theForegroundColor, &theExactColor)) {
        fprintf(stderr, "%s: Can't XAllocNamedColor(\"%s\").\n",
                ProgramName, Foreground);
        exit(1);
    }

    if (!XAllocNamedColor(theDisplay, theColormap,
                Background, &theBackgroundColor, &theExactColor)) {
        fprintf(stderr, "%s: Can't XAllocNamedColor(\"%s\").\n",
                ProgramName, Background);
        exit(1);
    }
}

/*
 * Routine to let user select a window using the mouse
 *
 * This routine originate in dsimple.c
 */

Window Select_Window(dpy)
     Display *dpy;
{
  int status;
  Cursor cursor;
  XEvent event;
  Window target_win = None, root = theRoot;
  int buttons = 0;

  /* Make the target cursor */
  cursor = theCursor;

  /* Grab the pointer using target cursor, letting it room all over */
  status = XGrabPointer(dpy, root, False,
                        ButtonPressMask|ButtonReleaseMask, GrabModeSync,
                        GrabModeAsync, root, cursor, CurrentTime);
  if (status != GrabSuccess) {
    fprintf(stderr, "%s: Can't grab the mouse.\n", ProgramName);
    exit(1);
  }

  /* Let the user select a window... */
  while ((target_win == None) || (buttons != 0)) {
    /* allow one more event */
    XAllowEvents(dpy, SyncPointer, CurrentTime);
    XWindowEvent(dpy, root, ButtonPressMask|ButtonReleaseMask, &event);
    switch (event.type) {
    case ButtonPress:
      if (target_win == None) {
        target_win = event.xbutton.subwindow; /* window selected */
        if (target_win == None) target_win = root;
      }
      buttons++;
      break;
    case ButtonRelease:
      if (buttons > 0) /* there may have been some down before we started */
        buttons--;
       break;
    }
  } 

  XUngrabPointer(dpy, CurrentTime);      /* Done with pointer */

  return(target_win);
}

/*
 * Window_With_Name: routine to locate a window with a given name on a display.
 *                   If no window with the given name is found, 0 is returned.
 *                   If more than one window has the given name, the first
 *                   one found will be returned.  Only top and its subwindows
 *                   are looked at.  Normally, top should be the RootWindow.
 *
 * This routine originate in dsimple.c
 */
Window Window_With_Name(dpy, top, name)
     Display *dpy;
     Window top;
     char *name;
{
        Window *children, dummy;
        unsigned int nchildren;
        int i;
        Window w=0;
        char *window_name;

        if (XFetchName(dpy, top, &window_name) && !strcmp(window_name, name))
          return(top);

        if (!XQueryTree(dpy, top, &dummy, &dummy, &children, &nchildren))
          return(0);

        for (i=0; i<nchildren; i++) {
                w = Window_With_Name(dpy, children[i], name);
                if (w)
                  break;
        }
        if (children) XFree ((char *)children);
        return(w);
}

/*
 *      スクリーン環境初期化
 */

void
InitScreen(DisplayName)
    char        *DisplayName;
{
  XSetWindowAttributes  theWindowAttributes;
  unsigned long         theWindowMask;
  Window                        theTempRoot;
  int                           WindowPointX;
  int                           WindowPointY;
  unsigned int          BorderWidth;
  int                           event_base, error_base;

  if (ForceBackend == 1 || (ForceBackend == 0 && getenv("WAYLAND_DISPLAY") != NULL && ToWindow != True)) {
#ifdef USE_WAYLAND
    GetResources();
    if (WaylandInit(Foreground, Background, ReverseVideo, NoShape, ClickThrough, ScaleFactor)) {
      UseWayland = True;
      RefreshMonitors();
      return;
    }
    if (ForceBackend == 1) {
      fprintf(stderr, "%s: Failed to initialize Wayland layer-shell backend.\n", ProgramName);
      exit(1);
    }
    fprintf(stderr, "%s: Wayland layer-shell unavailable, falling back to X11.\n", ProgramName);
#else
    if (ForceBackend == 1) {
      fprintf(stderr, "%s: Built without Wayland support.\n", ProgramName);
      exit(1);
    }
#endif
  }

  if ((theDisplay = XOpenDisplay(DisplayName)) == NULL) {
    fprintf(stderr, "%s: Can't open display", ProgramName);
    if (DisplayName != NULL) {
      fprintf(stderr, " %s.\n", DisplayName);
    } else {
      fprintf(stderr, ".\n");
    }
    exit(1);
  }

  GetResources();

  if (Synchronous == True) {
    fprintf(stderr,"Synchronizing.\n");
    XSynchronize(theDisplay,True);
  }

#ifdef SHAPE
  if (!NoShape && XShapeQueryExtension(theDisplay,
                                       &event_base, &error_base) == False) {
    fprintf(stderr, "Display not suported shape extension.\n");
    NoShape = True;
                                       }
#endif SHAPE

  theScreen = DefaultScreen(theDisplay);
  theDepth = DefaultDepth(theDisplay, theScreen);

  theRoot = RootWindow(theDisplay, theScreen);

  XGetGeometry(theDisplay, theRoot, &theTempRoot,
               &WindowPointX, &WindowPointY,
               &WindowWidth, &WindowHeight,
               &BorderWidth, &theDepth);

  SetupColors();
  if (!NoCursor) {
    MakeMouseCursor();
  }

  if (ToWindow && theTarget == None) {
    if (TargetName != NULL) {
      int i;

      for (i=0; i<5; i++) {
        theTarget = Window_With_Name(theDisplay, theRoot, TargetName);
        if (theTarget != None) break;
      }
      if (theTarget == None) {
        fprintf(stderr, "%s: No window with name '%s' exists.\n",
                ProgramName, TargetName);
        exit(1);
      }
    } else {
      theTarget = Select_Window(theDisplay);
      if (theTarget == theRoot) {
        theTarget = None;
        ToWindow = False;
      }
    }
    if (theTarget != None) {
      Window            QueryRoot, QueryParent, *QueryChildren;
      unsigned int      nchild;

      for (;;) {
        if (XQueryTree(theDisplay, theTarget, &QueryRoot,
                       &QueryParent, &QueryChildren, &nchild)) {
          XFree(QueryChildren);
          if (QueryParent == QueryRoot) break;
          theTarget = QueryParent;
        }
        else {
          fprintf(stderr, "%s: Target Lost.\n",ProgramName);
          exit(1);
        }
      }
    }
  }

  theWindowAttributes.background_pixel = theBackgroundColor.pixel;
  theWindowAttributes.override_redirect = True;

  theWindowMask = CWBackPixel | CWOverrideRedirect;
  if (!NoCursor) {
    theWindowAttributes.cursor = theCursor;
    theWindowMask |= CWCursor;
    if (!ToWindow) XChangeWindowAttributes(theDisplay, theRoot, CWCursor,
                                           &theWindowAttributes);
  }

  theWindow = XCreateWindow(theDisplay, theRoot, 0, 0,
                            BITMAP_WIDTH * ScaleFactor, BITMAP_HEIGHT * ScaleFactor,
                            0, theDepth, InputOutput, CopyFromParent,
                            theWindowMask, &theWindowAttributes);

  if (WindowName == NULL) WindowName = ProgramName;
  XStoreName(theDisplay, theWindow, WindowName);

  InitBitmapAndGCs();

#ifdef SHAPE
  if (ClickThrough && !NoShape) {
    XShapeCombineRectangles(theDisplay, theWindow, ShapeInput, 0, 0,
                            NULL, 0, ShapeSet, Unsorted);
  }
#endif

  AtomNetClientList = XInternAtom(theDisplay, "_NET_CLIENT_LIST", False);
  AtomNetWmState = XInternAtom(theDisplay, "_NET_WM_STATE", False);
  AtomNetWmStateFullscreen = XInternAtom(theDisplay, "_NET_WM_STATE_FULLSCREEN", False);
  AtomNetWmWindowOpacity = XInternAtom(theDisplay, "_NET_WM_WINDOW_OPACITY", False);

  if (XRRQueryExtension(theDisplay, &RandrEventBase, &RandrErrorBase)) {
    HasRandr = True;
    XRRSelectInput(theDisplay, theRoot,
                   RRScreenChangeNotifyMask | RROutputChangeNotifyMask);
  }
  RefreshMonitors();

  XSelectInput(theDisplay, theWindow, 
               ExposureMask|VisibilityChangeMask|KeyPressMask);

  XFlush(theDisplay);
}


/*
 *      SIGINT シグナル処理
 */

void
RestoreCursor()
{
  XSetWindowAttributes  theWindowAttributes;
  BitmapGCData *BitmapGCDataTablePtr;

  CloseControlSocket();

#ifdef USE_WAYLAND
  if (UseWayland) {
    WaylandCleanup();
    UseWayland = False;
  }
#endif

  if (theDisplay != NULL) {
    if (!NoCursor) {
      theWindowAttributes.cursor = None;
      XChangeWindowAttributes(theDisplay, theRoot, CWCursor,
                              &theWindowAttributes);
    }
    for (BitmapGCDataTablePtr = BitmapGCDataTable;
         BitmapGCDataTablePtr->GCCreatePtr != NULL;
         BitmapGCDataTablePtr++) {
      if (*(BitmapGCDataTablePtr->BitmapCreatePtr))
        XFreePixmap(theDisplay,*(BitmapGCDataTablePtr->BitmapCreatePtr));
      if (*(BitmapGCDataTablePtr->BitmapMasksPtr))
        XFreePixmap(theDisplay,*(BitmapGCDataTablePtr->BitmapMasksPtr));
      if (*(BitmapGCDataTablePtr->GCCreatePtr))
        XFreeGC(theDisplay,*(BitmapGCDataTablePtr->GCCreatePtr));
    }
    if (!NoCursor && theCursor) {
      XFreeCursor(theDisplay,theCursor);
    }
    XCloseDisplay(theDisplay);
    theDisplay = NULL;
  }
  exit(0);
}


static long long
MonotonicUsec(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000000LL + (long long)(ts.tv_nsec / 1000L);
}

static void
HandleQuitSignal(int sig)
{
    (void)sig;
    GotQuitSignal = 1;
}

static void
HandleHideSignal(int sig)
{
    if (sig == SIGUSR1) {
        PendingHideSignal = 1;
    } else if (sig == SIGUSR2) {
        PendingHideSignal = 2;
    }
}

static void
RefreshMonitors(void)
{
#ifdef USE_WAYLAND
    if (UseWayland) {
        WaylandMonitorInfo wlMons[MAX_MONITORS];
        int minX = 0, minY = 0, maxX = 0, maxY = 0;
        int count = WaylandGetMonitors(wlMons, MAX_MONITORS, &minX, &minY, &maxX, &maxY);
        NumMonitors = 0;
        for (int i = 0; i < count && NumMonitors < MAX_MONITORS; i++) {
            snprintf(Monitors[NumMonitors].name,
                     sizeof(Monitors[NumMonitors].name), "%s", wlMons[i].name);
            Monitors[NumMonitors].x = wlMons[i].x;
            Monitors[NumMonitors].y = wlMons[i].y;
            Monitors[NumMonitors].width = wlMons[i].width;
            Monitors[NumMonitors].height = wlMons[i].height;
            NumMonitors++;
        }
        DeskMinX = minX;
        DeskMinY = minY;
        DeskMaxX = maxX > minX ? maxX : minX + 1920;
        DeskMaxY = maxY > minY ? maxY : minY + 1080;
        WindowWidth = (unsigned int)(DeskMaxX - DeskMinX);
        WindowHeight = (unsigned int)(DeskMaxY - DeskMinY);
        return;
    }
#endif

    Window tempRoot;
    int rx, ry;
    unsigned int border, depth;

    if (XGetGeometry(theDisplay, theRoot, &tempRoot, &rx, &ry,
                     &WindowWidth, &WindowHeight, &border, &depth)) {
        DeskMinX = 0;
        DeskMinY = 0;
        DeskMaxX = (int)WindowWidth;
        DeskMaxY = (int)WindowHeight;
    }

    NumMonitors = 0;
    if (!HasRandr) {
        return;
    }

    int nmon = 0;
    XRRMonitorInfo *mons = XRRGetMonitors(theDisplay, theRoot, True, &nmon);
    if (mons == NULL) {
        return;
    }

    for (int i = 0; i < nmon && NumMonitors < MAX_MONITORS; i++) {
        char *atomName = XGetAtomName(theDisplay, mons[i].name);
        if (atomName != NULL) {
            snprintf(Monitors[NumMonitors].name,
                     sizeof(Monitors[NumMonitors].name), "%s", atomName);
            XFree(atomName);
        } else {
            snprintf(Monitors[NumMonitors].name,
                     sizeof(Monitors[NumMonitors].name), "monitor-%d", i);
        }
        Monitors[NumMonitors].x = mons[i].x;
        Monitors[NumMonitors].y = mons[i].y;
        Monitors[NumMonitors].width = mons[i].width;
        Monitors[NumMonitors].height = mons[i].height;
        NumMonitors++;
    }

    XRRFreeMonitors(mons);
}

static Bool
RectsIntersect(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh)
{
    return (ax < bx + bw) && (ax + aw > bx) && (ay < by + bh) && (ay + ah > by);
}

static int
ClampInt(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static unsigned char
ComputeCurrentAlpha(void)
{
    if (!TranslucencyEnabled) {
        return 255;
    }

    double tBase = (double)ClampInt(BaseTranslucency, 0, 100) / 100.0;
    double tMax = (double)ClampInt(MaxTranslucency, 0, 100) / 100.0;
    double translucency = tBase;

    if (CloseTranslucencyEnabled && (ExternalPointerValid || HaveRawMouse)) {
        int px = ExternalPointerValid ? ExternalPointerX : RawMouseX;
        int py = ExternalPointerValid ? ExternalPointerY : RawMouseY;
        double cx = (double)NekoX + (double)(BITMAP_WIDTH * ScaleFactor) * 0.5;
        double cy = (double)NekoY + (double)(BITMAP_HEIGHT * ScaleFactor) * 0.5;
        double dist = hypot((double)px - cx, (double)py - cy);

        if (dist <= (double)CloseRange) {
            translucency = tMax;
        } else if (!FadeStartEnabled || FadeStartRange <= CloseRange) {
            translucency = tBase;
        } else if (dist >= (double)FadeStartRange) {
            translucency = tBase;
        } else {
            /* Normalized logistic sigmoid: smooth S-curve hitting exact 0 at u=0 and 1 at u=1. */
            const double k = 10.0;
            double u = (dist - (double)CloseRange) / (double)(FadeStartRange - CloseRange);
            double s0 = 1.0 / (1.0 + exp(0.5 * k));
            double s1 = 1.0 / (1.0 + exp(-0.5 * k));
            double su = 1.0 / (1.0 + exp(-k * (u - 0.5)));
            double norm = (su - s0) / (s1 - s0);
            translucency = tMax + (tBase - tMax) * norm;
        }
    }

    int alpha = (int)lround((1.0 - translucency) * 255.0);
    return (unsigned char)ClampInt(alpha, 0, 255);
}

static int
CurrentToyPlayStrength(void)
{
    if (!CatToy.active) {
        return 0;
    }
    if (CatMind.cfg.enabled) {
        return CurrentMindDir.wantPlayToy;
    }
    if (ZoomiesActive) {
        return 2;
    }
    if (ToyIsMoving(&CatToy) || CatToy.ageSec < 12.0) {
        return 1;
    }
    return 0;
}

static void
DrawToyNow(void)
{
#ifdef USE_WAYLAND
    if (!UseWayland) {
        return;
    }
    if (IsHidden || !CatToy.active) {
        WaylandHideToy();
        return;
    }
    int baseTrans = TranslucencyEnabled ? ClampInt(BaseTranslucency, 0, 65) : 0;
    uint8_t baseA = (uint8_t)ClampInt((int)lround((1.0 - (double)baseTrans / 100.0) * 255.0), 40, 255);
    uint8_t effA = ToyComputeAlpha(&CatToy, baseA);
    WaylandDrawToy((int)lround(CatToy.x), (int)lround(CatToy.y),
                   ToyGetSpriteARGB(&CatToy),
                   TOY_BASE_SIZE, TOY_BASE_SIZE,
                   effA, CatToy.frameVersion);
#endif
}

static void
StepToyPhysics(long long nowUsec)
{
    double dtSec = (LastToyUpdateUsec > 0)
        ? (double)(nowUsec - LastToyUpdateUsec) / 1000000.0
        : 0.025;
    LastToyUpdateUsec = nowUsec;

    if (IsHidden) {
        DrawToyNow();
        return;
    }
    if (!CatToy.active) {
        return;
    }

    int catW = BITMAP_WIDTH * ScaleFactor;
    int catH = BITMAP_HEIGHT * ScaleFactor;
    double stepSec = IntervalTime > 1000L ? (double)IntervalTime / 1000000.0 : 0.125;
    double catVx = (NekoState >= NEKO_U_MOVE && NekoState <= NEKO_DR_MOVE) ? (double)NekoMoveDx / stepSec : 0.0;
    double catVy = (NekoState >= NEKO_U_MOVE && NekoState <= NEKO_DR_MOVE) ? (double)NekoMoveDy / stepSec : 0.0;
    int ptrX = ExternalPointerValid ? ExternalPointerX : RawMouseX;
    int ptrY = ExternalPointerValid ? ExternalPointerY : RawMouseY;
    int playStrength = CurrentToyPlayStrength();
    int aimCursor = (CatMind.cfg.enabled && CurrentMindDir.toyAimCursor) ? 1 : 0;

    ToyProcessCatContact(&CatToy, NekoX, NekoY, catW, catH,
                         catVx, catVy, ptrX, ptrY,
                         aimCursor, playStrength, ScaleFactor);
    ToyUpdate(&CatToy, dtSec, ScaleFactor, DeskMinX, DeskMinY, DeskMaxX, DeskMaxY);
    DrawToyNow();
}

static void RefreshAlphaNow(void);
static Bool IsOutputFullscreen(const char *name);
static Bool RectsIntersect(int ax, int ay, int aw, int ah, int bx, int by, int bw, int bh);
void SetNekoState(int SetValue);

static void
ScheduleNextWander(void)
{
    if (!WanderEnabled) {
        NextWanderUsec = 0;
        return;
    }
    int minS = WanderMinSec < 1 ? 1 : WanderMinSec;
    int maxS = WanderMaxSec < minS ? minS : WanderMaxSec;
    double u = (double)rand() / ((double)RAND_MAX + 1.0);
    double waitSec = (double)minS + u * (double)(maxS - minS);
    NextWanderUsec = MonotonicUsec() + (long long)(waitSec * 1000000.0);
}

static Bool
PointOnFullscreenMonitor(int x, int y, int catW, int catH)
{
    if (!HideOnFullscreen || !ExternalFullscreenSource || NumFullscreenOutputs == 0) {
        return False;
    }
    for (int i = 0; i < NumMonitors; i++) {
        if (IsOutputFullscreen(Monitors[i].name)) {
            if (RectsIntersect(x, y, catW, catH,
                               Monitors[i].x, Monitors[i].y,
                               Monitors[i].width, Monitors[i].height)) {
                return True;
            }
        }
    }
    return False;
}

static Bool
PickWanderTarget(int *outX, int *outY)
{
    int catW = BITMAP_WIDTH * ScaleFactor;
    int catH = BITMAP_HEIGHT * ScaleFactor;
    int margin = 24;
    int minX = DeskMinX + margin;
    int minY = DeskMinY + margin;
    int maxX = DeskMaxX - catW - margin;
    int maxY = DeskMaxY - catH - margin;
    if (maxX <= minX) { minX = DeskMinX; maxX = DeskMaxX - catW; }
    if (maxY <= minY) { minY = DeskMinY; maxY = DeskMaxY - catH; }
    if (maxX < minX || maxY < minY) {
        return False;
    }

    double effMax = (double)(MaxDistance > MinDistance ? MaxDistance : MinDistance);
    int bestX = NekoX, bestY = NekoY;
    int bestScore = -1000000;
    Bool found = False;

    for (int attempt = 0; attempt < 24; attempt++) {
        int cx, cy;
        if (WanderRadius > 0) {
            double angle = ((double)rand() / ((double)RAND_MAX + 1.0)) * 6.28318530718;
            double minR = (double)WanderRadius * 0.3;
            if (minR > 90.0) minR = 90.0;
            double r = minR + ((double)rand() / ((double)RAND_MAX + 1.0)) * ((double)WanderRadius - minR);
            cx = NekoX + (int)round(cos(angle) * r);
            cy = NekoY + (int)round(sin(angle) * r);
            cx = ClampInt(cx, minX, maxX);
            cy = ClampInt(cy, minY, maxY);
        } else {
            cx = minX + (maxX > minX ? rand() % (maxX - minX + 1) : 0);
            cy = minY + (maxY > minY ? rand() % (maxY - minY + 1) : 0);
        }

        double travel = hypot((double)(cx - NekoX), (double)(cy - NekoY));
        if (travel < 24.0) {
            continue;
        }
        if (PointOnFullscreenMonitor(cx, cy, catW, catH)) {
            continue;
        }

        int score = 100;
        if (ExternalPointerValid || HaveRawMouse) {
            double ax = (double)cx + (double)catW * 0.5;
            double ay = (double)cy + (double)catH;
            double dCur = hypot((double)MouseX - ax, (double)MouseY - ay);
            if (MinDistance > 0 && dCur < (double)MinDistance + 30.0) {
                score -= 200;
            }
            if (MaxDistance > 0 && (MaxDistanceMode == MAX_DIST_COMFORT || MaxDistanceMode == MAX_DIST_LEASH)
                && dCur > effMax - 30.0) {
                score -= 150;
            }
        }
        if (travel >= 80.0) {
            score += 20;
        }

        if (!found || score > bestScore) {
            bestScore = score;
            bestX = cx;
            bestY = cy;
            found = True;
            if (score >= 120) {
                break;
            }
        }
    }

    if (!found) {
        return False;
    }
    *outX = bestX;
    *outY = bestY;
    return True;
}

static void
ScheduleNextZoomies(void)
{
    if (!ZoomiesEnabled) {
        NextZoomiesUsec = 0;
        return;
    }
    int minS = ZoomiesMinSec < 1 ? 1 : ZoomiesMinSec;
    int maxS = ZoomiesMaxSec < minS ? minS : ZoomiesMaxSec;
    double u = (double)rand() / ((double)RAND_MAX + 1.0);
    double waitSec = (double)minS + u * (double)(maxS - minS);
    NextZoomiesUsec = MonotonicUsec() + (long long)(waitSec * 1000000.0);
}

static Bool
PickZoomiesTarget(int *outX, int *outY)
{
    int catW = BITMAP_WIDTH * ScaleFactor;
    int catH = BITMAP_HEIGHT * ScaleFactor;
    int minX = DeskMinX;
    int minY = DeskMinY;
    int maxX = DeskMaxX - catW;
    int maxY = DeskMaxY - catH;
    if (maxX < minX || maxY < minY) {
        return False;
    }

    double effMax = (double)(MaxDistance > MinDistance ? MaxDistance : MinDistance);
    int bestX = NekoX, bestY = NekoY;
    int bestScore = -1000000;
    Bool found = False;

    for (int attempt = 0; attempt < 40; attempt++) {
        int cx, cy;
        /* ~30% of waypoints aim right at an edge so the cat darts to paw/scratch at it. */
        int edgeRoll = rand() % 10;
        if (edgeRoll < 3) {
            int side = rand() % 4;
            cx = minX + (maxX > minX ? rand() % (maxX - minX + 1) : 0);
            cy = minY + (maxY > minY ? rand() % (maxY - minY + 1) : 0);
            if (side == 0) cx = minX;
            else if (side == 1) cx = maxX;
            else if (side == 2) cy = minY;
            else cy = maxY;
        } else {
            cx = minX + (maxX > minX ? rand() % (maxX - minX + 1) : 0);
            cy = minY + (maxY > minY ? rand() % (maxY - minY + 1) : 0);
        }

        double travel = hypot((double)(cx - NekoX), (double)(cy - NekoY));
        if (travel < 48.0) {
            continue;
        }
        if (PointOnFullscreenMonitor(cx, cy, catW, catH)) {
            continue;
        }

        int score = 100;
        if (ExternalPointerValid || HaveRawMouse) {
            double ax = (double)cx + (double)catW * 0.5;
            double ay = (double)cy + (double)catH;
            double dCur = hypot((double)MouseX - ax, (double)MouseY - ay);
            if (MinDistance > 0 && dCur < (double)MinDistance + 16.0) {
                score -= 500;
            }
            if (MaxDistance > 0 && MaxDistanceMode != MAX_DIST_OFF && dCur > effMax - 16.0) {
                score -= 500;
            }
        }
        if (travel >= 220.0) score += 50;
        if (travel >= 420.0) score += 40;

        if (!found || score > bestScore) {
            bestScore = score;
            bestX = cx;
            bestY = cy;
            found = True;
            if (score >= 190) {
                break;
            }
        }
    }

    if (!found) {
        return False;
    }
    *outX = bestX;
    *outY = bestY;
    return True;
}

static void
StartZoomies(void)
{
    int dur = ZoomiesDurationSec < 1 ? 1 : ZoomiesDurationSec;
    ZoomiesActive = True;
    ZoomiesEndUsec = MonotonicUsec() + (long long)dur * 1000000LL;
    Wandering = False;
    ZoomiesHasTarget = False;
    ZoomiesPawTicksLeft = 0;
    if (PickZoomiesTarget(&ZoomiesTargetX, &ZoomiesTargetY)) {
        ZoomiesHasTarget = True;
    }
    SetNekoState(NEKO_AWAKE);
}

static const char *
MaxDistanceModeName(int mode)
{
    switch (mode) {
    case MAX_DIST_COMFORT:   return "comfort";
    case MAX_DIST_ATTENTION: return "attention";
    case MAX_DIST_LEASH:     return "leash";
    default:                 return "off";
    }
}

static int
ParseMaxDistanceMode(const char *s)
{
    if (s == NULL) return MAX_DIST_OFF;
    if (strcmp(s, "comfort") == 0 || strcmp(s, "hysteresis") == 0) return MAX_DIST_COMFORT;
    if (strcmp(s, "attention") == 0 || strcmp(s, "radius") == 0) return MAX_DIST_ATTENTION;
    if (strcmp(s, "leash") == 0 || strcmp(s, "tether") == 0) return MAX_DIST_LEASH;
    return MAX_DIST_OFF;
}

static Bool
SegmentIntersectsRect(double x0, double y0, double x1, double y1,
                      double rx, double ry, double rw, double rh)
{
    double minX = rx, maxX = rx + rw;
    double minY = ry, maxY = ry + rh;
    double dx = x1 - x0;
    double dy = y1 - y0;
    double t0 = 0.0, t1 = 1.0;

    double p[4] = { -dx, dx, -dy, dy };
    double q[4] = { x0 - minX, maxX - x0, y0 - minY, maxY - y0 };

    for (int i = 0; i < 4; i++) {
        if (p[i] == 0.0) {
            if (q[i] < 0.0) return False;
        } else {
            double r = q[i] / p[i];
            if (p[i] < 0.0) {
                if (r > t1) return False;
                if (r > t0) t0 = r;
            } else {
                if (r < t0) return False;
                if (r < t1) t1 = r;
            }
        }
    }
    return t0 <= t1 ? True : False;
}

static Bool
CheckPointerTouchCat(int x0, int y0, int x1, int y1)
{
    if (x0 == x1 && y0 == y1) {
        return False;
    }
    double catW = (double)(BITMAP_WIDTH * ScaleFactor);
    double catH = (double)(BITMAP_HEIGHT * ScaleFactor);
    /* Inset by 1px so resting at the default bottom-center anchor (y = NekoY + catH)
     * and moving away from the sleeping cat does not trigger a false wake. */
    double inset = (catW > 4.0 && catH > 4.0) ? 1.0 : 0.0;
    return SegmentIntersectsRect((double)x0, (double)y0, (double)x1, (double)y1,
                                 (double)NekoX + inset, (double)NekoY + inset,
                                 catW - 2.0 * inset, catH - 2.0 * inset);
}

static Bool
WouldMoveBeBlocked(void)
{
    if (NekoMoveDx == 0 && NekoMoveDy == 0) {
        return True;
    }
    int nx = NekoX + NekoMoveDx;
    int ny = NekoY + NekoMoveDy;
    int maxX = DeskMaxX - BITMAP_WIDTH * ScaleFactor;
    int maxY = DeskMaxY - BITMAP_HEIGHT * ScaleFactor;
    if (nx < DeskMinX) nx = DeskMinX;
    if (nx > maxX) nx = maxX;
    if (ny < DeskMinY) ny = DeskMinY;
    if (ny > maxY) ny = maxY;
    return (nx == NekoX && ny == NekoY) ? True : False;
}

static Bool
IsOutputFullscreen(const char *name)
{
    for (int i = 0; i < NumFullscreenOutputs; i++) {
        if (strcmp(FullscreenOutputs[i], name) == 0) {
            return True;
        }
    }
    return False;
}

static Bool
CheckEwmhFullscreen(void)
{
    if (UseWayland || theDisplay == NULL) {
        return False;
    }
    if (AtomNetClientList == None || AtomNetWmState == None || AtomNetWmStateFullscreen == None) {
        return False;
    }

    Atom actualType;
    int actualFormat;
    unsigned long nitems = 0, bytesAfter = 0;
    unsigned char *data = NULL;

    CheckingEwmh = True;
    int status = XGetWindowProperty(theDisplay, theRoot, AtomNetClientList,
                                    0, 4096, False, XA_WINDOW,
                                    &actualType, &actualFormat, &nitems, &bytesAfter, &data);
    if (status != Success || data == NULL) {
        CheckingEwmh = False;
        return False;
    }

    Window *windows = (Window *)data;
    Bool found = False;
    int catW = BITMAP_WIDTH * ScaleFactor;
    int catH = BITMAP_HEIGHT * ScaleFactor;

    for (unsigned long i = 0; i < nitems && !found; i++) {
        Window w = windows[i];
        if (w == theWindow || w == theRoot) {
            continue;
        }

        Atom stType;
        int stFmt;
        unsigned long stCount = 0, stAfter = 0;
        unsigned char *stData = NULL;

        if (XGetWindowProperty(theDisplay, w, AtomNetWmState,
                               0, 64, False, XA_ATOM,
                               &stType, &stFmt, &stCount, &stAfter, &stData) != Success
            || stData == NULL) {
            continue;
        }

        Bool isFs = False;
        Atom *atoms = (Atom *)stData;
        for (unsigned long j = 0; j < stCount; j++) {
            if (atoms[j] == AtomNetWmStateFullscreen) {
                isFs = True;
                break;
            }
        }
        XFree(stData);

        if (!isFs) {
            continue;
        }

        XWindowAttributes attr;
        if (!XGetWindowAttributes(theDisplay, w, &attr) || attr.map_state != IsViewable) {
            continue;
        }

        if (HideAnyMonitor) {
            found = True;
            break;
        }

        int rx = 0, ry = 0;
        Window child;
        if (XTranslateCoordinates(theDisplay, w, theRoot, 0, 0, &rx, &ry, &child)) {
            if (RectsIntersect(NekoX, NekoY, catW, catH, rx, ry, attr.width, attr.height)) {
                found = True;
            }
        }
    }

    XFree(data);
    CheckingEwmh = False;
    return found;
}

static Bool
ShouldBeHidden(void)
{
    if (ManualHidden) {
        return True;
    }
    if (!HideOnFullscreen) {
        return False;
    }
    if (ExternalFullscreenSource) {
        if (NumFullscreenOutputs == 0) {
            return False;
        }
        if (HideAnyMonitor || NumMonitors <= 1) {
            return True;
        }
        int catW = BITMAP_WIDTH * ScaleFactor;
        int catH = BITMAP_HEIGHT * ScaleFactor;
        for (int i = 0; i < NumMonitors; i++) {
            if (IsOutputFullscreen(Monitors[i].name)) {
                if (RectsIntersect(NekoX, NekoY, catW, catH,
                                   Monitors[i].x, Monitors[i].y,
                                   Monitors[i].width, Monitors[i].height)) {
                    return True;
                }
            }
        }
        return False;
    }
    return CheckEwmhFullscreen();
}

static Bool
CanSleepCompletelyWhileHidden(void)
{
    if (!IsHidden) {
        return False;
    }
    if (ManualHidden) {
        return True;
    }
    if (!ExternalFullscreenSource) {
        return False;
    }
    if (HideAnyMonitor || NumMonitors <= 1) {
        return NumFullscreenOutputs > 0;
    }
    for (int i = 0; i < NumMonitors; i++) {
        if (!IsOutputFullscreen(Monitors[i].name)) {
            return False;
        }
    }
    return True;
}

static Animation
CurrentNekoAnimation(void)
{
    if (NekoState != NEKO_SLEEP) {
        return AnimationPattern[NekoState][NekoTickCount & 0x1];
    }
    return AnimationPattern[NekoState][(NekoTickCount >> 2) & 0x1];
}

static void
InitControlSocket(void)
{
    for (int i = 0; i < MAX_CONTROL_CLIENTS; i++) {
        ControlClients[i].fd = -1;
        ControlClients[i].len = 0;
    }

    if (ControlSocketPath == NULL || ControlSocketPath[0] == '\0') {
        return;
    }

    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        fprintf(stderr, "%s: Failed to create control socket: %s\n",
                ProgramName, strerror(errno));
        return;
    }

    struct sockaddr_un addr;
    memset(&addr, 0, sizeof(addr));
    addr.sun_family = AF_UNIX;
    if (strlen(ControlSocketPath) >= sizeof(addr.sun_path)) {
        fprintf(stderr, "%s: Control socket path too long.\n", ProgramName);
        close(fd);
        return;
    }
    snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", ControlSocketPath);

    unlink(ControlSocketPath);
    if (bind(fd, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        fprintf(stderr, "%s: Failed to bind control socket %s: %s\n",
                ProgramName, ControlSocketPath, strerror(errno));
        close(fd);
        return;
    }
    chmod(ControlSocketPath, 0600);

    if (listen(fd, 8) < 0) {
        fprintf(stderr, "%s: Failed to listen on control socket: %s\n",
                ProgramName, strerror(errno));
        close(fd);
        unlink(ControlSocketPath);
        return;
    }

    ControlListenFd = fd;
}

static void
CloseControlSocket(void)
{
    for (int i = 0; i < MAX_CONTROL_CLIENTS; i++) {
        if (ControlClients[i].fd >= 0) {
            close(ControlClients[i].fd);
            ControlClients[i].fd = -1;
            ControlClients[i].len = 0;
        }
    }
    if (ControlListenFd >= 0) {
        close(ControlListenFd);
        ControlListenFd = -1;
    }
    if (ControlSocketPath != NULL && ControlSocketPath[0] != '\0') {
        unlink(ControlSocketPath);
    }
}

static void
SendReply(int fd, const char *msg)
{
    size_t len = strlen(msg);
    ssize_t unused = write(fd, msg, len);
    (void)unused;
}

static void
HandleControlCommand(int fd, char *line)
{
    /* Strip trailing CR/LF/spaces */
    size_t n = strlen(line);
    while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r' || line[n - 1] == ' ' || line[n - 1] == '\t')) {
        line[--n] = '\0';
    }
    while (*line == ' ' || *line == '\t') {
        line++;
    }
    if (*line == '\0') {
        return;
    }

    if (strcmp(line, "HIDE") == 0) {
        ManualHidden = True;
        UpdateHiddenState();
        SendReply(fd, "OK\n");
    } else if (strcmp(line, "SHOW") == 0) {
        ManualHidden = False;
        UpdateHiddenState();
        SendReply(fd, "OK\n");
    } else if (strcmp(line, "TOGGLE") == 0) {
        ManualHidden = !ManualHidden;
        UpdateHiddenState();
        SendReply(fd, "OK\n");
    } else if (strncmp(line, "AUTO_HIDE_ANY ", 14) == 0) {
        HideAnyMonitor = atoi(line + 14) ? True : False;
        UpdateHiddenState();
        SendReply(fd, "OK\n");
    } else if (strncmp(line, "AUTO_HIDE ", 10) == 0) {
        HideOnFullscreen = atoi(line + 10) ? True : False;
        UpdateHiddenState();
        SendReply(fd, "OK\n");
    } else if (strcmp(line, "FULLSCREEN_OUTPUTS") == 0 || strncmp(line, "FULLSCREEN_OUTPUTS ", 19) == 0) {
        ExternalFullscreenSource = True;
        NumFullscreenOutputs = 0;
        if (strlen(line) > 19) {
            char *p = line + 19;
            while (*p != '\0' && NumFullscreenOutputs < MAX_FS_OUTPUTS) {
                while (*p == ' ' || *p == '\t' || *p == ',') {
                    p++;
                }
                if (*p == '\0') {
                    break;
                }
                char *start = p;
                while (*p != '\0' && *p != ' ' && *p != '\t' && *p != ',') {
                    p++;
                }
                size_t tokLen = (size_t)(p - start);
                if (tokLen >= sizeof(FullscreenOutputs[0])) {
                    tokLen = sizeof(FullscreenOutputs[0]) - 1;
                }
                memcpy(FullscreenOutputs[NumFullscreenOutputs], start, tokLen);
                FullscreenOutputs[NumFullscreenOutputs][tokLen] = '\0';
                NumFullscreenOutputs++;
            }
        }
        UpdateHiddenState();
        SendReply(fd, "OK\n");
    } else if (strncmp(line, "CHASE_CONFIG ", 13) == 0) {
        int minD = MinDistance, maxD = MaxDistance, persist = PersistentSleep ? 1 : 0;
        char modeBuf[32] = "off";
        if (sscanf(line + 13, "%d %d %31s %d", &minD, &maxD, modeBuf, &persist) == 4) {
            MinDistance = minD < 0 ? 0 : minD;
            MaxDistance = maxD < 0 ? 0 : maxD;
            MaxDistanceMode = ParseMaxDistanceMode(modeBuf);
            PersistentSleep = persist ? True : False;
            PendingSleepTouch = False;
            MoveIntent = MOVE_INTENT_IDLE;
            SendReply(fd, "OK\n");
        } else {
            SendReply(fd, "ERR invalid CHASE_CONFIG\n");
        }
    } else if (strncmp(line, "TRANSLUCENCY_CONFIG ", 20) == 0) {
        int en = 1, baseT = 25, closeEn = 1, maxT = 80, closeR = 120, fadeEn = 1, fadeR = 360;
        if (sscanf(line + 20, "%d %d %d %d %d %d %d",
                   &en, &baseT, &closeEn, &maxT, &closeR, &fadeEn, &fadeR) == 7) {
            TranslucencyEnabled = en ? True : False;
            BaseTranslucency = ClampInt(baseT, 0, 100);
            CloseTranslucencyEnabled = closeEn ? True : False;
            MaxTranslucency = ClampInt(maxT, 0, 100);
            CloseRange = ClampInt(closeR, 0, 5000);
            FadeStartEnabled = fadeEn ? True : False;
            FadeStartRange = ClampInt(fadeR, 0, 5000);
            RefreshAlphaNow();
            SendReply(fd, "OK\n");
        } else {
            SendReply(fd, "ERR invalid TRANSLUCENCY_CONFIG\n");
        }
    } else if (strncmp(line, "WANDER_CONFIG ", 14) == 0) {
        int en = 1, minS = 30, maxS = 90, rad = 450;
        if (sscanf(line + 14, "%d %d %d %d", &en, &minS, &maxS, &rad) == 4) {
            WanderEnabled = en ? True : False;
            WanderMinSec = ClampInt(minS, 1, 86400);
            WanderMaxSec = ClampInt(maxS, WanderMinSec, 86400);
            WanderRadius = ClampInt(rad, 0, 10000);
            if (!WanderEnabled) {
                Wandering = False;
                NextWanderUsec = 0;
            } else if (NekoState == NEKO_SLEEP) {
                ScheduleNextWander();
            }
            SendReply(fd, "OK\n");
        } else {
            SendReply(fd, "ERR invalid WANDER_CONFIG\n");
        }
    } else if (strncmp(line, "ZOOMIES_CONFIG ", 15) == 0) {
        int en = 1, minS = 900, maxS = 2700, durS = 15;
        if (sscanf(line + 15, "%d %d %d %d", &en, &minS, &maxS, &durS) == 4) {
            ZoomiesEnabled = en ? True : False;
            ZoomiesMinSec = ClampInt(minS, 1, 86400);
            ZoomiesMaxSec = ClampInt(maxS, ZoomiesMinSec, 86400);
            ZoomiesDurationSec = ClampInt(durS, 1, 600);
            if (!ZoomiesEnabled) {
                ZoomiesActive = False;
                ZoomiesHasTarget = False;
                ZoomiesPawTicksLeft = 0;
                NextZoomiesUsec = 0;
            } else if (!ZoomiesActive) {
                ScheduleNextZoomies();
            }
            SendReply(fd, "OK\n");
        } else {
            SendReply(fd, "ERR invalid ZOOMIES_CONFIG\n");
        }
    } else if (strcmp(line, "TRIGGER_ZOOMIES") == 0) {
        if (!IsHidden) {
            if (CatMind.cfg.enabled) {
                MindApplyStimulus(&CatMind, MIND_STIM_ZOOMIES);
            }
            StartZoomies();
        }
        SendReply(fd, "OK\n");
    } else if (strncmp(line, "MIND_CONFIG ", 12) == 0) {
        int en = 1, playP = 55, boldP = 55, socP = 55;
        int enerP = (int)lround(CatMind.cfg.energetic * 100.0);
        int parsed = sscanf(line + 12, "%d %d %d %d %d", &en, &playP, &boldP, &socP, &enerP);
        if (parsed == 4 || parsed == 5) {
            MindSetConfig(&CatMind, en, playP, boldP, socP, enerP);
            SendReply(fd, "OK\n");
        } else {
            SendReply(fd, "ERR invalid MIND_CONFIG\n");
        }
    } else if (strncmp(line, "MIND_STIMULUS ", 14) == 0) {
        const char *st = line + 14;
        if (strcmp(st, "pet") == 0) {
            MindApplyStimulus(&CatMind, MIND_STIM_PET);
            SendReply(fd, "OK\n");
        } else if (strcmp(st, "play") == 0) {
            MindApplyStimulus(&CatMind, MIND_STIM_PLAY);
            SendReply(fd, "OK\n");
        } else if (strcmp(st, "startle") == 0) {
            MindApplyStimulus(&CatMind, MIND_STIM_STARTLE);
            if (!IsHidden) {
                LastAlertUsec = MonotonicUsec();
                SetNekoState(NEKO_AWAKE);
            }
            SendReply(fd, "OK\n");
        } else if (strcmp(st, "zoomies") == 0) {
            MindApplyStimulus(&CatMind, MIND_STIM_ZOOMIES);
            if (!IsHidden) {
                StartZoomies();
            }
            SendReply(fd, "OK\n");
        } else {
            SendReply(fd, "ERR unknown stimulus\n");
        }
    } else if (strcmp(line, "MIND_STATUS") == 0) {
        char mBuf[512];
        MindFormatStatus(&CatMind, mBuf, sizeof(mBuf));
        SendReply(fd, mBuf);
    } else if (strncmp(line, "TOY_CONFIG ", 11) == 0) {
        int en = 1, minS = 240, maxS = 720, lifeS = 90;
        if (sscanf(line + 11, "%d %d %d %d", &en, &minS, &maxS, &lifeS) == 4) {
            ToySetConfig(&CatToy, en, minS, maxS, lifeS);
            DrawToyNow();
            SendReply(fd, "OK\n");
        } else {
            SendReply(fd, "ERR invalid TOY_CONFIG\n");
        }
    } else if (strcmp(line, "SPAWN_TOY") == 0 || strncmp(line, "SPAWN_TOY ", 10) == 0) {
        int typeOrRand = -1;
        if (strlen(line) > 10) {
            ToyType parsed;
            if (ToyParseType(line + 10, &parsed)) {
                typeOrRand = (int)parsed;
            }
        }
        int catW = BITMAP_WIDTH * ScaleFactor;
        int catH = BITMAP_HEIGHT * ScaleFactor;
        int ptrX = ExternalPointerValid ? ExternalPointerX : (DeskMinX + (DeskMaxX - DeskMinX) / 2);
        int ptrY = ExternalPointerValid ? ExternalPointerY : (DeskMinY + (DeskMaxY - DeskMinY) / 2);
        ToySpawn(&CatToy, typeOrRand,
                 NekoX, NekoY, catW, catH,
                 ptrX, ptrY, ExternalPointerValid ? 1 : 0,
                 ScaleFactor, DeskMinX, DeskMinY, DeskMaxX, DeskMaxY);
        LastToyUpdateUsec = MonotonicUsec();
        DrawToyNow();
        SendReply(fd, "OK\n");
    } else if (strcmp(line, "CLEAR_TOY") == 0) {
        ToyClear(&CatToy);
        DrawToyNow();
        SendReply(fd, "OK\n");
    } else if (strcmp(line, "TOY_STATUS") == 0) {
        char tBuf[256];
        ToyFormatStatus(&CatToy, ScaleFactor, tBuf, sizeof(tBuf));
        SendReply(fd, tBuf);
    } else if (strncmp(line, "POINTER ", 8) == 0) {
        int px = 0, py = 0;
        if (sscanf(line + 8, "%d %d", &px, &py) == 2) {
            long long nowPtr = MonotonicUsec();
            double ptrDt = (LastPointerUsec > 0) ? (double)(nowPtr - LastPointerUsec) / 1000000.0 : 0.025;
            LastPointerUsec = nowPtr;
            if (!IsHidden) {
                int oldX = ExternalPointerValid ? ExternalPointerX : px;
                int oldY = ExternalPointerValid ? ExternalPointerY : py;
                if (CheckPointerTouchCat(oldX, oldY, px, py)) {
                    PendingMindTouch = True;
                    if (NekoState == NEKO_SLEEP && PersistentSleep) {
                        PendingSleepTouch = True;
                    }
                }
                if (ToyProcessCursor(&CatToy, oldX, oldY, px, py, ptrDt, ScaleFactor,
                                     DeskMinX, DeskMinY, DeskMaxX, DeskMaxY)) {
                    DrawToyNow();
                }
            }
            ExternalPointerX = px;
            ExternalPointerY = py;
            ExternalPointerValid = True;
            if (!IsHidden && TranslucencyEnabled && CloseTranslucencyEnabled) {
                RefreshAlphaNow();
            }
        }
        /* Silent fire-and-forget for high-frequency pointer updates. */
    } else if (strcmp(line, "ACTIVE_WINDOW") == 0) {
        ExternalFocusValid = False;
    } else if (strncmp(line, "ACTIVE_WINDOW ", 14) == 0) {
        int fx = 0, fy = 0, fw = 0, fh = 0;
        if (sscanf(line + 14, "%d %d %d %d", &fx, &fy, &fw, &fh) == 4 && fw > 0 && fh > 0) {
            if (!ExternalFocusValid
                || abs(fx - ExternalFocusX) > 40 || abs(fy - ExternalFocusY) > 40
                || abs(fw - ExternalFocusW) > 60 || abs(fh - ExternalFocusH) > 60) {
                PendingWindowNovelty = True;
            }
            ExternalFocusX = fx;
            ExternalFocusY = fy;
            ExternalFocusW = fw;
            ExternalFocusH = fh;
            ExternalFocusValid = True;
        } else {
            ExternalFocusValid = False;
        }
    } else if (strcmp(line, "STATUS") == 0) {
        char outList[512];
        outList[0] = '\0';
        for (int i = 0; i < NumFullscreenOutputs; i++) {
            if (i > 0) {
                strncat(outList, ",", sizeof(outList) - strlen(outList) - 1);
            }
            strncat(outList, FullscreenOutputs[i], sizeof(outList) - strlen(outList) - 1);
        }
        char reply[1024];
        snprintf(reply, sizeof(reply),
                 "backend=%s hidden=%d manual=%d auto_hide=%d any_monitor=%d scale=%d state=%d pos=%d,%d ptr=%d,%d min_dist=%d max_dist=%d max_mode=%s persist_sleep=%d alpha=%u wander=%d wander_en=%d zoomies=%d zoomies_en=%d mood=%s toy=%s monitors=%d fs_outputs=%s\n",
                 UseWayland ? "wayland" : "x11",
                 IsHidden ? 1 : 0,
                 ManualHidden ? 1 : 0,
                 HideOnFullscreen ? 1 : 0,
                 HideAnyMonitor ? 1 : 0,
                 ScaleFactor,
                 NekoState,
                 NekoX, NekoY,
                 ExternalPointerValid ? ExternalPointerX : MouseX,
                 ExternalPointerValid ? ExternalPointerY : MouseY,
                 MinDistance,
                 MaxDistance,
                 MaxDistanceModeName(MaxDistanceMode),
                 PersistentSleep ? 1 : 0,
                 (unsigned int)ComputeCurrentAlpha(),
                 Wandering ? 1 : 0,
                 WanderEnabled ? 1 : 0,
                 ZoomiesActive ? 1 : 0,
                 ZoomiesEnabled ? 1 : 0,
                 CatMind.cfg.enabled ? MindMoodName(CatMind.mood) : "classic",
                 CatToy.active ? ToyTypeName(CatToy.type) : "none",
                 NumMonitors,
                 outList);
        SendReply(fd, reply);
    } else if (strcmp(line, "QUIT") == 0) {
        GotQuitSignal = 1;
        SendReply(fd, "OK\n");
    } else {
        SendReply(fd, "ERR unknown command\n");
    }
}

static void
ProcessControlEvents(struct pollfd *pfds, int listenIdx, int clientStartIdx)
{
    if (listenIdx >= 0 && (pfds[listenIdx].revents & POLLIN)) {
        for (;;) {
            int cfd = accept(ControlListenFd, NULL, NULL);
            if (cfd < 0) {
                break;
            }
            int flags = fcntl(cfd, F_GETFL, 0);
            if (flags >= 0) {
                fcntl(cfd, F_SETFL, flags | O_NONBLOCK);
            }
            fcntl(cfd, F_SETFD, FD_CLOEXEC);
            int placed = 0;
            for (int i = 0; i < MAX_CONTROL_CLIENTS; i++) {
                if (ControlClients[i].fd < 0) {
                    ControlClients[i].fd = cfd;
                    ControlClients[i].len = 0;
                    placed = 1;
                    break;
                }
            }
            if (!placed) {
                close(cfd);
            }
        }
    }

    int pIdx = clientStartIdx;
    for (int i = 0; i < MAX_CONTROL_CLIENTS; i++) {
        if (ControlClients[i].fd < 0) {
            continue;
        }
        short rev = pfds[pIdx++].revents;
        if (rev & (POLLIN | POLLHUP | POLLERR)) {
            char tmp[256];
            ssize_t r = read(ControlClients[i].fd, tmp, sizeof(tmp));
            if (r <= 0) {
                if (r < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
                    continue;
                }
                if (ControlClients[i].len > 0) {
                    ControlClients[i].buf[ControlClients[i].len] = '\0';
                    HandleControlCommand(ControlClients[i].fd, ControlClients[i].buf);
                }
                close(ControlClients[i].fd);
                ControlClients[i].fd = -1;
                ControlClients[i].len = 0;
                continue;
            }
            for (ssize_t k = 0; k < r; k++) {
                char c = tmp[k];
                if (c == '\n') {
                    ControlClients[i].buf[ControlClients[i].len] = '\0';
                    HandleControlCommand(ControlClients[i].fd, ControlClients[i].buf);
                    ControlClients[i].len = 0;
                } else if (ControlClients[i].len + 1 < CONTROL_BUF_SIZE) {
                    ControlClients[i].buf[ControlClients[i].len++] = c;
                }
            }
        }
    }
}

/*
 *      インターバル
 */

void
Interval()
{
    if (RaiseWindowDelay > 0) {
        RaiseWindowDelay--;
    }
}


/*
 *      ティックカウント処理
 */

void
TickCount()
{
    if (++NekoTickCount >= MAX_TICK) {
        NekoTickCount = 0;
    }

    if (NekoTickCount % 2 == 0) {
        if (NekoStateCount < MAX_TICK) {
            NekoStateCount++;
        }
    }
}


/*
 *      猫状態設定
 */

void
SetNekoState(SetValue)
    int         SetValue;
{
    NekoTickCount = 0;
    NekoStateCount = 0;
    PendingSleepTouch = False;
    if (SetValue == NEKO_STOP || SetValue == NEKO_SLEEP
        || SetValue == NEKO_U_TOGI || SetValue == NEKO_D_TOGI
        || SetValue == NEKO_L_TOGI || SetValue == NEKO_R_TOGI) {
        MoveIntent = MOVE_INTENT_IDLE;
        Wandering = False;
    }
    if (SetValue == NEKO_SLEEP) {
        ScheduleNextWander();
    }

    NekoState = SetValue;
}


/*
 *      猫描画処理
 */

static void
LookupSpriteBits(GC *gcPtr, const char **pixelBitsOut, const char **maskBitsOut)
{
    for (BitmapGCData *p = BitmapGCDataTable; p->GCCreatePtr != NULL; p++) {
        if (p->GCCreatePtr == gcPtr) {
            *pixelBitsOut = p->PixelPattern[NekoMoyou];
            *maskBitsOut = p->MaskPattern[NekoMoyou];
            return;
        }
    }
    *pixelBitsOut = BitmapGCDataTable[0].PixelPattern[NekoMoyou];
    *maskBitsOut = BitmapGCDataTable[0].MaskPattern[NekoMoyou];
}

void
DrawNeko(x, y, DrawAnime)
    int         x;
    int         y;
    Animation   DrawAnime;
{
/*@@@@@@*/
    register GC         DrawGC = *(DrawAnime.TickGCPtr);
    register Pixmap     DrawMask = *(DrawAnime.TickMaskPtr);

    if (IsHidden) {
        NekoLastX = x;
        NekoLastY = y;
        NekoLastGC = DrawGC;
        return;
    }

    unsigned char alpha = ComputeCurrentAlpha();
    CurrentAlpha = alpha;

#ifdef USE_WAYLAND
    if (UseWayland) {
        const char *pixBits = NULL;
        const char *mskBits = NULL;
        LookupSpriteBits(DrawAnime.TickGCPtr, &pixBits, &mskBits);
        WaylandDrawFrame(x, y, pixBits, mskBits, alpha);
        DontMapped = 0;
        NekoLastX = x;
        NekoLastY = y;
        NekoLastGC = DrawGC;
        return;
    }
#endif

    if (AtomNetWmWindowOpacity != None && (alpha != LastAppliedX11Alpha || DontMapped)) {
        unsigned long opacity = (unsigned long)(((double)alpha / 255.0) * 4294967295.0);
        XChangeProperty(theDisplay, theWindow, AtomNetWmWindowOpacity, XA_CARDINAL,
                        32, PropModeReplace, (unsigned char *)&opacity, 1);
        LastAppliedX11Alpha = alpha;
    }

    if ((x != NekoLastX) || (y != NekoLastY)
                || (DrawGC != NekoLastGC) || DontMapped) {
      XWindowChanges    theChanges;

      theChanges.x = x;
      theChanges.y = y;
      XConfigureWindow(theDisplay, theWindow, CWX | CWY, &theChanges);
#ifdef SHAPE
      if (NoShape == False) {
        XShapeCombineMask(theDisplay, theWindow, ShapeBounding,
                          0, 0, DrawMask, ShapeSet);

      }
#endif SHAPE
      if (DontMapped) {
        XMapWindow(theDisplay, theWindow);
        XRaiseWindow(theDisplay, theWindow);
        DontMapped = 0;
      }
      XFillRectangle(theDisplay, theWindow, DrawGC,
                     0, 0,
                     BITMAP_WIDTH * ScaleFactor,
                     BITMAP_HEIGHT * ScaleFactor);
    }

    XFlush(theDisplay);

    NekoLastX = x;
    NekoLastY = y;

    NekoLastGC = DrawGC;
}


static void
RefreshAlphaNow(void)
{
    if (IsHidden || DontMapped) {
        CurrentAlpha = ComputeCurrentAlpha();
        return;
    }
    unsigned char newAlpha = ComputeCurrentAlpha();
    if (newAlpha != CurrentAlpha) {
        DrawNeko(NekoX, NekoY, CurrentNekoAnimation());
    }
}

static void
UpdateHiddenState(void)
{
    Bool wantHidden = ShouldBeHidden();

    if (wantHidden && !IsHidden) {
#ifdef USE_WAYLAND
        if (UseWayland) {
            WaylandHide();
        } else
#endif
        {
            XUnmapWindow(theDisplay, theWindow);
            XFlush(theDisplay);
        }
        IsHidden = True;
        DontMapped = True;
    } else if (!wantHidden && IsHidden) {
        IsHidden = False;
        DrawNeko(NekoX, NekoY, CurrentNekoAnimation());
    }
}


/*
 *      猫再描画処理
 */

void
RedrawNeko()
{
  if (IsHidden || NekoLastGC == 0) {
    return;
  }
  XFillRectangle(theDisplay, theWindow, NekoLastGC,
                 0, 0,
                 BITMAP_WIDTH * ScaleFactor,
                 BITMAP_HEIGHT * ScaleFactor);

  XFlush(theDisplay);
}


/*
 *      猫移動方法決定
 *
 *      This sets the direction that the neko is moving.
 *
 */

void
NekoDirection()
{
    int                 NewState;
    double              LargeX, LargeY;
    double              Length;
    double              SinTheta;

    if (NekoMoveDx == 0 && NekoMoveDy == 0) {
        NewState = NEKO_STOP;
    } else {
        LargeX = (double)NekoMoveDx;
        LargeY = (double)(-NekoMoveDy);
        Length = sqrt(LargeX * LargeX + LargeY * LargeY);
        SinTheta = LargeY / Length;

        if (NekoMoveDx > 0) {
            if (SinTheta > SinPiPer8Times3) {
                NewState = NEKO_U_MOVE;
            } else if ((SinTheta <= SinPiPer8Times3)
                        && (SinTheta > SinPiPer8)) {
                NewState = NEKO_UR_MOVE;
            } else if ((SinTheta <= SinPiPer8)
                        && (SinTheta > -(SinPiPer8))) {
                NewState = NEKO_R_MOVE;
            } else if ((SinTheta <= -(SinPiPer8))
                        && (SinTheta > -(SinPiPer8Times3))) {
                NewState = NEKO_DR_MOVE;
            } else {
                NewState = NEKO_D_MOVE;
            }
        } else {
            if (SinTheta > SinPiPer8Times3) {
                NewState = NEKO_U_MOVE;
            } else if ((SinTheta <= SinPiPer8Times3)
                        && (SinTheta > SinPiPer8)) {
                NewState = NEKO_UL_MOVE;
            } else if ((SinTheta <= SinPiPer8)
                        && (SinTheta > -(SinPiPer8))) {
                NewState = NEKO_L_MOVE;
            } else if ((SinTheta <= -(SinPiPer8))
                        && (SinTheta > -(SinPiPer8Times3))) {
                NewState = NEKO_DL_MOVE;
            } else {
                NewState = NEKO_D_MOVE;
            }
        }
    }

    if (NekoState != NewState) {
        SetNekoState(NewState);
    }
}


/*
 *      猫壁ぶつかり判定
 */

Bool
IsWindowOver()
{
    Bool        ReturnValue = False;

    if (NekoY <= DeskMinY) {
        NekoY = DeskMinY;
        ReturnValue = True;
    } else if (NekoY >= DeskMaxY - BITMAP_HEIGHT * ScaleFactor) {
        NekoY = DeskMaxY - BITMAP_HEIGHT * ScaleFactor;
        ReturnValue = True;
    }
    if (NekoX <= DeskMinX) {
        NekoX = DeskMinX;
        ReturnValue = True;
    } else if (NekoX >= DeskMaxX - BITMAP_WIDTH * ScaleFactor) {
        NekoX = DeskMaxX - BITMAP_WIDTH * ScaleFactor;
        ReturnValue = True;
    }

    return(ReturnValue);
}


/*
 *      猫移動状況判定
 */

Bool
IsNekoDontMove()
{
    if (NekoX == NekoLastX && NekoY == NekoLastY) {
        return(True);
    } else {
        return(False);
    }
}


/*
 *      猫移動開始判定
 */

Bool
IsNekoMoveStart()
{
    /* Persistent sleeping: once asleep, only wake when the cursor actually passes over the cat. */
    if (NekoState == NEKO_SLEEP && PersistentSleep) {
        Bool touched = PendingSleepTouch;
        PendingSleepTouch = False;
        if (!touched && HaveRawMouse) {
            touched = CheckPointerTouchCat(PrevRawMouseX, PrevRawMouseY, RawMouseX, RawMouseY);
        }
        return touched;
    }

    Bool mouseMoved = !((PrevMouseX >= MouseX - IdleSpace
                         && PrevMouseX <= MouseX + IdleSpace) &&
                        (PrevMouseY >= MouseY - IdleSpace
                         && PrevMouseY <= MouseY + IdleSpace) &&
                        (PrevTarget == theTarget));

    Bool isWallScratch = (NekoState == NEKO_U_TOGI || NekoState == NEKO_D_TOGI
                          || NekoState == NEKO_L_TOGI || NekoState == NEKO_R_TOGI);

    int effMinDist = MinDistance + (CatMind.cfg.enabled ? CurrentMindDir.extraMinDist : 0);

    if (effMinDist > 0) {
        double deadband = 2.0;
        /* Too close: wake up and run away from the cursor (unless pinned in a corner). */
        if (LastTargetDistance < (double)effMinDist - deadband) {
            if (WouldMoveBeBlocked()) {
                return False;
            }
            return isWallScratch ? mouseMoved : True;
        }
        if (LastTargetDistance <= (double)effMinDist + deadband) {
            if (CatMind.cfg.enabled && CurrentMindDir.playOrbitDir != 0 && !WouldMoveBeBlocked()) {
                return True;
            }
            return False;
        }
    }

    if (CatMind.cfg.enabled && (CurrentMindDir.wantAttention || CurrentMindDir.playOrbitDir != 0)
        && !WouldMoveBeBlocked() && (NekoMoveDx != 0 || NekoMoveDy != 0)) {
        return True;
    }

    if (CatToy.active && CurrentToyPlayStrength() > 0
        && !WouldMoveBeBlocked() && (NekoMoveDx != 0 || NekoMoveDy != 0)) {
        return True;
    }

    if (MaxDistance > 0 && MaxDistanceMode != MAX_DIST_OFF) {
        double effMax = (double)(MaxDistance > effMinDist ? MaxDistance : effMinDist);

        if (MaxDistanceMode == MAX_DIST_COMFORT) {
            if (LastTargetDistance <= effMax) {
                return False;
            }
            if (WouldMoveBeBlocked()) {
                return False;
            }
            return isWallScratch ? mouseMoved : True;
        }
        if (MaxDistanceMode == MAX_DIST_ATTENTION) {
            if (LastTargetDistance > (double)MaxDistance) {
                return False;
            }
            if (WouldMoveBeBlocked()) {
                return False;
            }
            /* Wake on mouse motion inside attention radius, or on newly entering the radius. */
            if (PrevTargetDistance > (double)MaxDistance) {
                return True;
            }
            return mouseMoved;
        }
        if (MaxDistanceMode == MAX_DIST_LEASH) {
            if (LastTargetDistance > effMax && !WouldMoveBeBlocked()) {
                return True;
            }
        }
    }

    if (MinDistance > 0 && WouldMoveBeBlocked()) {
        return False;
    }

    return mouseMoved;
}


/*
 *      猫移動 dx, dy 計算
 */

void
CalcDxDy()
{
    Window              QueryRoot, QueryChild;
    int                 AbsoluteX, AbsoluteY;
    int                 RelativeX, RelativeY;
    unsigned int        ModKeyMask;
    double              LargeX, LargeY;
    double              DoubleLength, Length;

    if (ExternalPointerValid) {
        AbsoluteX = ExternalPointerX;
        AbsoluteY = ExternalPointerY;
    } else if (!UseWayland && theDisplay != NULL) {
        XQueryPointer(theDisplay, theWindow,
                       &QueryRoot, &QueryChild,
                       &AbsoluteX, &AbsoluteY,
                       &RelativeX, &RelativeY,
                       &ModKeyMask);
    } else {
        AbsoluteX = NekoX + (BITMAP_WIDTH * ScaleFactor) / 2 - XOffset;
        AbsoluteY = NekoY + BITMAP_HEIGHT * ScaleFactor - YOffset;
    }

    if (HaveRawMouse) {
        PrevRawMouseX = RawMouseX;
        PrevRawMouseY = RawMouseY;
    } else {
        PrevRawMouseX = AbsoluteX;
        PrevRawMouseY = AbsoluteY;
        HaveRawMouse = True;
    }
    RawMouseX = AbsoluteX;
    RawMouseY = AbsoluteY;

    PrevMouseX = MouseX;
    PrevMouseY = MouseY;
    PrevTarget = theTarget;

    MouseX = AbsoluteX+XOffset;
    MouseY = AbsoluteY+YOffset;

    if (ToFocus && ExternalFocusValid && ExternalFocusW > 0 && ExternalFocusH > 0) {
      if (MouseX < ExternalFocusX + BITMAP_WIDTH * ScaleFactor / 2)
        LargeX = (double)(ExternalFocusX + XOffset - NekoX);
      else if (MouseX > ExternalFocusX + ExternalFocusW - BITMAP_WIDTH * ScaleFactor / 2)
        LargeX = (double)(ExternalFocusX + ExternalFocusW + XOffset - NekoX - BITMAP_WIDTH * ScaleFactor);
      else
        LargeX = (double)(MouseX - NekoX - BITMAP_WIDTH * ScaleFactor / 2);

      LargeY = (double)(ExternalFocusY + YOffset - NekoY - BITMAP_HEIGHT * ScaleFactor);
    } else if (!UseWayland && theDisplay != NULL) {
    if (ToFocus) {
      int               revert;

      XGetInputFocus(theDisplay, &theTarget, &revert);

      if (theTarget != theRoot
          && theTarget != PointerRoot && theTarget != None) {
        Window          QueryParent, *QueryChildren;
        unsigned int    nchild;

        for (;;) {
          if (XQueryTree(theDisplay, theTarget, &QueryRoot,
                         &QueryParent, &QueryChildren, &nchild)) {
            XFree(QueryChildren);
            if (QueryParent == QueryRoot) break;
            theTarget = QueryParent;
          }
          else {
            theTarget = None;
            break;
          }
        }
      }
      else {
        theTarget = None;
      }
    }

    if ((ToWindow || ToFocus) && theTarget != None) {
      int                       status;
      XWindowAttributes         theTargetAttributes;

      status =
        XGetWindowAttributes(theDisplay, theTarget, &theTargetAttributes);

      if (ToWindow && status == 0) {
        fprintf(stderr, "%s: '%s', Target Lost.\n",ProgramName, WindowName);
        RestoreCursor();
      }

      if (theTargetAttributes.x+theTargetAttributes.width > 0 
          && theTargetAttributes.x < (int)WindowWidth
          && theTargetAttributes.y+theTargetAttributes.height > 0 
          && theTargetAttributes.y < (int)WindowHeight
          && theTargetAttributes.map_state == IsViewable) {
        if (ToFocus) {
          if (MouseX < theTargetAttributes.x+BITMAP_WIDTH*ScaleFactor/2)
            LargeX = (double)(theTargetAttributes.x + XOffset - NekoX);
          else if (MouseX > theTargetAttributes.x+theTargetAttributes.width
                   -BITMAP_WIDTH*ScaleFactor/2)
            LargeX = (double)(theTargetAttributes.x + theTargetAttributes.width
                              + XOffset - NekoX - BITMAP_WIDTH * ScaleFactor);
          else 
            LargeX = (double)(MouseX - NekoX - BITMAP_WIDTH * ScaleFactor / 2);

          LargeY = (double)(theTargetAttributes.y
                            + YOffset - NekoY - BITMAP_HEIGHT * ScaleFactor);
        }
        else {
          MouseX = theTargetAttributes.x 
            + theTargetAttributes.width / 2 + XOffset;
          MouseY = theTargetAttributes.y + YOffset;
          LargeX = (double)(MouseX - NekoX - BITMAP_WIDTH * ScaleFactor / 2);
          LargeY = (double)(MouseY - NekoY - BITMAP_HEIGHT * ScaleFactor);
        }
      }
      else {
        LargeX = (double)(MouseX - NekoX - BITMAP_WIDTH * ScaleFactor/ 2);
        LargeY = (double)(MouseY - NekoY - BITMAP_HEIGHT * ScaleFactor);
      }
    }
    else {
      LargeX = (double)(MouseX - NekoX - BITMAP_WIDTH * ScaleFactor / 2);
      LargeY = (double)(MouseY - NekoY - BITMAP_HEIGHT * ScaleFactor);
    }
    } /* end X11 target/focus block */
    else {
      LargeX = (double)(MouseX - NekoX - BITMAP_WIDTH * ScaleFactor / 2);
      LargeY = (double)(MouseY - NekoY - BITMAP_HEIGHT * ScaleFactor);
    }

    DoubleLength = LargeX * LargeX + LargeY * LargeY;
    PrevTargetDistance = LastTargetDistance;
    Length = DoubleLength > 0.0 ? sqrt(DoubleLength) : 0.0;
    LastTargetDistance = Length;

    int effMinDist = MinDistance + (CatMind.cfg.enabled ? CurrentMindDir.extraMinDist : 0);
    double deadband = (effMinDist > 0) ? 2.0 : 0.0;

    if (ZoomiesActive) {
        double zoomSpeed = NekoSpeed * 1.6;
        if (zoomSpeed < NekoSpeed + 4.0) {
            zoomSpeed = NekoSpeed + 4.0;
        }
        double effMax = (double)(MaxDistance > MinDistance ? MaxDistance : MinDistance);

        /* Still strictly obey distance bounds during zoomies! */
        if (MinDistance > 0 && Length < (double)MinDistance - deadband) {
            ZoomiesHasTarget = False;
            ZoomiesPawTicksLeft = 0;
            MoveIntent = MOVE_INTENT_FLEEING;
            double fleeLargeX = LargeX;
            double fleeLargeY = LargeY;
            const int edgeMargin = 10;
            double edgePushX = (double)(BITMAP_WIDTH * ScaleFactor);
            double edgePushY = (double)(BITMAP_HEIGHT * ScaleFactor);
            if (RawMouseX <= DeskMinX + edgeMargin) fleeLargeX -= edgePushX;
            else if (RawMouseX >= DeskMaxX - 1 - edgeMargin) fleeLargeX += edgePushX;
            if (RawMouseY <= DeskMinY + edgeMargin) fleeLargeY -= edgePushY;
            else if (RawMouseY >= DeskMaxY - 1 - edgeMargin) fleeLargeY += edgePushY;
            double fleeLen = hypot(fleeLargeX, fleeLargeY);
            double ux = fleeLen > 1e-6 ? (-fleeLargeX / fleeLen) : 1.0;
            double uy = fleeLen > 1e-6 ? (-fleeLargeY / fleeLen) : 0.0;
            double retreat = (double)MinDistance - Length;
            double step = retreat <= zoomSpeed ? retreat : zoomSpeed;
            NekoMoveDx = (int)round(step * ux);
            NekoMoveDy = (int)round(step * uy);
            return;
        }
        if (MaxDistance > 0 && MaxDistanceMode != MAX_DIST_OFF && Length > effMax) {
            ZoomiesHasTarget = False;
            ZoomiesPawTicksLeft = 0;
            MoveIntent = MOVE_INTENT_CHASING;
            double remaining = Length - (double)(MinDistance > 0 ? MinDistance : 0);
            double step = zoomSpeed;
            if (MaxDistanceMode == MAX_DIST_LEASH) {
                double overshoot = Length - effMax;
                if (overshoot > step) step = overshoot;
            }
            if (remaining <= step) step = remaining;
            NekoMoveDx = (int)round((step * LargeX) / Length);
            NekoMoveDy = (int)round((step * LargeY) / Length);
            return;
        }
        if (ZoomiesPawTicksLeft > 0) {
            NekoMoveDx = NekoMoveDy = 0;
            return;
        }
        if (CatToy.active) {
            double toyCx, toyCy;
            ToyGetCenter(&CatToy, ScaleFactor, &toyCx, &toyCy);
            double toyToMouse = hypot(toyCx - (double)MouseX, toyCy - (double)MouseY);
            if (MinDistance == 0 || toyToMouse >= (double)MinDistance - 24.0) {
                double tx = toyCx - ((double)NekoX + (double)(BITMAP_WIDTH * ScaleFactor) * 0.5);
                double ty = toyCy - ((double)NekoY + (double)(BITMAP_HEIGHT * ScaleFactor) * 0.6);
                double tLen = hypot(tx, ty);
                if (tLen > 4.0) {
                    double step = tLen <= zoomSpeed ? tLen : zoomSpeed;
                    NekoMoveDx = (int)round((step * tx) / tLen);
                    NekoMoveDy = (int)round((step * ty) / tLen);
                    return;
                }
            }
        }
        if (!ZoomiesHasTarget) {
            if (PickZoomiesTarget(&ZoomiesTargetX, &ZoomiesTargetY)) {
                ZoomiesHasTarget = True;
            } else {
                NekoMoveDx = NekoMoveDy = 0;
                return;
            }
        }
        double zx = (double)(ZoomiesTargetX - NekoX);
        double zy = (double)(ZoomiesTargetY - NekoY);
        double zLen = hypot(zx, zy);
        if (zLen < 4.0) {
            ZoomiesHasTarget = False;
            /* ~45% chance to pause and playfully paw/claw, otherwise dart straight to a new target! */
            if ((rand() % 100) < 45) {
                ZoomiesPawTicksLeft = 4 + (rand() % 5);
                NekoMoveDx = NekoMoveDy = 0;
            } else if (PickZoomiesTarget(&ZoomiesTargetX, &ZoomiesTargetY)) {
                ZoomiesHasTarget = True;
                zx = (double)(ZoomiesTargetX - NekoX);
                zy = (double)(ZoomiesTargetY - NekoY);
                zLen = hypot(zx, zy);
                double step = zLen <= zoomSpeed ? zLen : zoomSpeed;
                NekoMoveDx = zLen > 1e-6 ? (int)round((step * zx) / zLen) : 0;
                NekoMoveDy = zLen > 1e-6 ? (int)round((step * zy) / zLen) : 0;
            } else {
                NekoMoveDx = NekoMoveDy = 0;
            }
        } else if (zLen <= zoomSpeed) {
            NekoMoveDx = ZoomiesTargetX - NekoX;
            NekoMoveDy = ZoomiesTargetY - NekoY;
        } else {
            NekoMoveDx = (int)round((zoomSpeed * zx) / zLen);
            NekoMoveDy = (int)round((zoomSpeed * zy) / zLen);
        }
        return;
    }

    if (Wandering) {
        double effMax = (double)(MaxDistance > MinDistance ? MaxDistance : MinDistance);
        Bool mouseMoved = !((PrevMouseX >= MouseX - IdleSpace
                             && PrevMouseX <= MouseX + IdleSpace) &&
                            (PrevMouseY >= MouseY - IdleSpace
                             && PrevMouseY <= MouseY + IdleSpace) &&
                            (PrevTarget == theTarget));
        Bool interrupt = False;
        if (MinDistance > 0 && Length < (double)MinDistance - deadband) {
            interrupt = True;
        } else if (MaxDistance > 0
                   && (MaxDistanceMode == MAX_DIST_COMFORT || MaxDistanceMode == MAX_DIST_LEASH)
                   && Length > effMax) {
            interrupt = True;
        } else if (HaveRawMouse && CheckPointerTouchCat(PrevRawMouseX, PrevRawMouseY, RawMouseX, RawMouseY)) {
            interrupt = True;
        } else if (!PersistentSleep && MaxDistanceMode != MAX_DIST_COMFORT && mouseMoved
                   && (MaxDistanceMode != MAX_DIST_ATTENTION || MaxDistance <= 0 || Length <= (double)MaxDistance)) {
            interrupt = True;
        }

        if (interrupt) {
            Wandering = False;
        } else {
            double wx = (double)(WanderTargetX - NekoX);
            double wy = (double)(WanderTargetY - NekoY);
            double wLen = hypot(wx, wy);
            double strollSpeed = NekoSpeed * 0.75;
            if (strollSpeed < 2.0) {
                strollSpeed = NekoSpeed;
            }
            if (wLen < 2.0) {
                Wandering = False;
                NekoMoveDx = NekoMoveDy = 0;
            } else if (wLen <= strollSpeed) {
                NekoMoveDx = WanderTargetX - NekoX;
                NekoMoveDy = WanderTargetY - NekoY;
            } else {
                NekoMoveDx = (int)round((strollSpeed * wx) / wLen);
                NekoMoveDy = (int)round((strollSpeed * wy) / wLen);
            }
            return;
        }
    }

    double effSpeed = NekoSpeed * (CatMind.cfg.enabled ? CurrentMindDir.speedMult : 1.0);
    if (effSpeed < 2.0) effSpeed = 2.0;

    if (effMinDist > 0 && Length < (double)effMinDist - deadband) {
        /* Cursor is inside personal space: flee away from the cursor until >= effMinDist.
         * When the cursor sits on a screen edge or corner, push the virtual flee source
         * slightly off-screen past that edge so the user can shoo the cat inward away from
         * edges and out of corners instead of only sliding laterally. */
        MoveIntent = MOVE_INTENT_FLEEING;
        double fleeLargeX = LargeX;
        double fleeLargeY = LargeY;
        const int edgeMargin = 10;
        double edgePushX = (double)(BITMAP_WIDTH * ScaleFactor);
        double edgePushY = (double)(BITMAP_HEIGHT * ScaleFactor);

        if (RawMouseX <= DeskMinX + edgeMargin) {
            fleeLargeX -= edgePushX;
        } else if (RawMouseX >= DeskMaxX - 1 - edgeMargin) {
            fleeLargeX += edgePushX;
        }
        if (RawMouseY <= DeskMinY + edgeMargin) {
            fleeLargeY -= edgePushY;
        } else if (RawMouseY >= DeskMaxY - 1 - edgeMargin) {
            fleeLargeY += edgePushY;
        }

        double fleeLen = hypot(fleeLargeX, fleeLargeY);
        double ux, uy;
        if (fleeLen > 1e-6) {
            ux = -fleeLargeX / fleeLen;
            uy = -fleeLargeY / fleeLen;
        } else {
            double cx = (double)(DeskMinX + DeskMaxX) * 0.5 - (double)(NekoX + BITMAP_WIDTH * ScaleFactor / 2);
            double cy = (double)(DeskMinY + DeskMaxY) * 0.5 - (double)(NekoY + BITMAP_HEIGHT * ScaleFactor);
            double cl = sqrt(cx * cx + cy * cy);
            if (cl > 1e-6) {
                ux = cx / cl;
                uy = cy / cl;
            } else {
                ux = 1.0;
                uy = 0.0;
            }
        }
        double retreat = (double)effMinDist - Length;
        double step = (retreat <= effSpeed) ? retreat : effSpeed;
        NekoMoveDx = (int)round(step * ux);
        NekoMoveDy = (int)round(step * uy);
        if (NekoMoveDx == 0 && NekoMoveDy == 0) {
            if (fabs(ux) >= fabs(uy)) {
                NekoMoveDx = ux >= 0.0 ? 1 : -1;
            } else {
                NekoMoveDy = uy >= 0.0 ? 1 : -1;
            }
        }
    } else if (CatToy.active && CurrentToyPlayStrength() > 0
               && !(MaxDistance > 0
                    && (MaxDistanceMode == MAX_DIST_COMFORT || MaxDistanceMode == MAX_DIST_LEASH)
                    && Length > (double)(MaxDistance > effMinDist ? MaxDistance : effMinDist))) {
        int playStr = CurrentToyPlayStrength();
        if (playStr == 1 && CatMind.cfg.enabled && CurrentMindDir.stalkPause) {
            MoveIntent = MOVE_INTENT_IDLE;
            NekoMoveDx = NekoMoveDy = 0;
        } else {
            double toyCx, toyCy;
            ToyGetCenter(&CatToy, ScaleFactor, &toyCx, &toyCy);
            /* Respect personal space: if the toy sits inside effMinDist of the cursor, wait on the ring! */
            double goalX = toyCx;
            double goalY = toyCy;
            if (effMinDist > 0) {
                double mx = toyCx - (double)MouseX;
                double my = toyCy - (double)MouseY;
                double mLen = hypot(mx, my);
                double safeR = (double)effMinDist + 16.0;
                if (mLen < safeR) {
                    if (mLen < 1e-4) {
                        mx = ((double)NekoX + (double)(BITMAP_WIDTH * ScaleFactor) * 0.5) - (double)MouseX;
                        my = ((double)NekoY + (double)(BITMAP_HEIGHT * ScaleFactor) * 0.5) - (double)MouseY;
                        mLen = hypot(mx, my);
                    }
                    if (mLen > 1e-4) {
                        goalX = (double)MouseX + (mx / mLen) * safeR;
                        goalY = (double)MouseY + (my / mLen) * safeR;
                    }
                }
            }
            double catCx = (double)NekoX + (double)(BITMAP_WIDTH * ScaleFactor) * 0.5;
            double catCy = (double)NekoY + (double)(BITMAP_HEIGHT * ScaleFactor) * 0.6;
            double dx = goalX - catCx;
            double dy = goalY - catCy;
            double dLen = hypot(dx, dy);
            double toyChaseSpeed = effSpeed * (playStr >= 2 ? 1.15 : 0.85);
            if (toyChaseSpeed < 2.0) toyChaseSpeed = 2.0;
            if (dLen <= 6.0) {
                MoveIntent = MOVE_INTENT_IDLE;
                NekoMoveDx = NekoMoveDy = 0;
            } else if (dLen <= toyChaseSpeed) {
                MoveIntent = MOVE_INTENT_CHASING;
                NekoMoveDx = (int)round(dx);
                NekoMoveDy = (int)round(dy);
            } else {
                MoveIntent = MOVE_INTENT_CHASING;
                NekoMoveDx = (int)round((toyChaseSpeed * dx) / dLen);
                NekoMoveDy = (int)round((toyChaseSpeed * dy) / dLen);
            }
        }
    } else if (Length == 0.0 || (effMinDist > 0 && Length <= (double)effMinDist + deadband)) {
        MoveIntent = MOVE_INTENT_IDLE;
        if (CatMind.cfg.enabled && CurrentMindDir.playOrbitDir != 0 && Length > 10.0) {
            /* Playful toy-wiggle orbit: dart sideways along the personal-space arc! */
            double tx = -LargeY / Length;
            double ty = LargeX / Length;
            double oStep = effSpeed * 0.80;
            NekoMoveDx = (int)round(tx * oStep * (double)CurrentMindDir.playOrbitDir);
            NekoMoveDy = (int)round(ty * oStep * (double)CurrentMindDir.playOrbitDir);
        } else {
            NekoMoveDx = NekoMoveDy = 0;
        }
    } else if (CatMind.cfg.enabled && CurrentMindDir.stalkPause) {
        /* Curious stalk-and-pause: freeze watchfully between cautious creeps. */
        NekoMoveDx = NekoMoveDy = 0;
    } else if (MaxDistance > 0 && MaxDistanceMode == MAX_DIST_ATTENTION
               && Length > (double)MaxDistance) {
        MoveIntent = MOVE_INTENT_IDLE;
        NekoMoveDx = NekoMoveDy = 0;
    } else if (MaxDistance > 0 && MaxDistanceMode == MAX_DIST_COMFORT) {
        double effMax = (double)(MaxDistance > effMinDist ? MaxDistance : effMinDist);
        if (Length > effMax) {
            MoveIntent = MOVE_INTENT_CHASING;
        } else if (CatMind.cfg.enabled && (CurrentMindDir.wantAttention || CurrentMindDir.playOrbitDir != 0)
                   && Length > (double)effMinDist + 45.0) {
            /* Attention-seeking or playful wiggle draws the cat politely closer to the perimeter. */
            MoveIntent = MOVE_INTENT_CHASING;
        } else if (MoveIntent != MOVE_INTENT_CHASING) {
            MoveIntent = MOVE_INTENT_IDLE;
            NekoMoveDx = NekoMoveDy = 0;
        }

        if (MoveIntent == MOVE_INTENT_CHASING) {
            double remaining = Length - (double)(effMinDist > 0 ? effMinDist : 0);
            double step = (remaining <= effSpeed) ? remaining : effSpeed;
            NekoMoveDx = (int)round((step * LargeX) / Length);
            NekoMoveDy = (int)round((step * LargeY) / Length);
        }
    } else {
        MoveIntent = MOVE_INTENT_CHASING;
        double remaining = Length - (double)(effMinDist > 0 ? effMinDist : 0);
        double step = effSpeed;

        if (MaxDistance > 0 && MaxDistanceMode == MAX_DIST_LEASH) {
            double effMax = (double)(MaxDistance > effMinDist ? MaxDistance : effMinDist);
            if (Length > effMax) {
                double overshoot = Length - effMax;
                if (overshoot > step) {
                    step = overshoot;
                }
            }
        }

        if (remaining <= step) {
            NekoMoveDx = (int)round((remaining * LargeX) / Length);
            NekoMoveDy = (int)round((remaining * LargeY) / Length);
        } else {
            NekoMoveDx = (int)round((step * LargeX) / Length);
            NekoMoveDy = (int)round((step * LargeY) / Length);
        }
    }
}


/*
 *      動作解析猫描画処理
 */

static void
StartMoving(Bool wakingFromSleep)
{
    long long now = MonotonicUsec();
    Bool shouldAlert = False;

    if (wakingFromSleep) {
        shouldAlert = True;
    } else if (CatMind.cfg.enabled) {
        Bool cooldownReady = (LastAlertUsec == 0) || ((now - LastAlertUsec) >= 12000000LL);
        if (CurrentMindDir.alertTrigger && (cooldownReady || CatMind.nervousness >= 0.75)) {
            shouldAlert = True;
        } else if (NekoState == NEKO_STOP && NekoStateCount >= 24 && cooldownReady
                   && !CurrentMindDir.stalkPause && CurrentMindDir.mood != MIND_CURIOUS
                   && CurrentMindDir.wantPlayToy == 0) {
            shouldAlert = True;
        }
    } else {
        shouldAlert = (LastAlertUsec == 0) || ((now - LastAlertUsec) >= 6000000LL);
    }

    if (shouldAlert) {
        LastAlertUsec = now;
        SetNekoState(NEKO_AWAKE);
    } else {
        NekoDirection();
    }
}

void
NekoThinkDraw()
{
    long long nowUsec = MonotonicUsec();
    double tickDtSec = (LastMindUpdateUsec > 0)
        ? (double)(nowUsec - LastMindUpdateUsec) / 1000000.0
        : (double)IntervalTime / 1000000.0;
    if (tickDtSec < 0.01) tickDtSec = 0.01;
    if (tickDtSec > 0.5) tickDtSec = 0.5;

    /* Autonomous toy discovery when awake & active */
    if (CatToy.cfg.enabled && !CatToy.active && !IsHidden) {
        int allowSpawn = (NekoState != NEKO_SLEEP);
        double rateMult = 1.0;
        if (CatMind.cfg.enabled) {
            if (CatMind.mood == MIND_NAPPING || CatMind.mood == MIND_NERVOUS) {
                allowSpawn = 0;
            } else if (CatMind.mood == MIND_PLAYFUL || CatMind.mood == MIND_EXPLORING) {
                rateMult = 1.5;
            }
        }
        if (ToyTickSpawnTimer(&CatToy, tickDtSec * rateMult, allowSpawn)) {
            int catW = BITMAP_WIDTH * ScaleFactor;
            int catH = BITMAP_HEIGHT * ScaleFactor;
            int ptrX = ExternalPointerValid ? ExternalPointerX : RawMouseX;
            int ptrY = ExternalPointerValid ? ExternalPointerY : RawMouseY;
            ToySpawn(&CatToy, -1, NekoX, NekoY, catW, catH,
                     ptrX, ptrY, 0, ScaleFactor,
                     DeskMinX, DeskMinY, DeskMaxX, DeskMaxY);
            LastToyUpdateUsec = nowUsec;
            DrawToyNow();
        }
    }

    if (CatMind.cfg.enabled) {
        double dtSec = tickDtSec;
        LastMindUpdateUsec = nowUsec;

        int catW = BITMAP_WIDTH * ScaleFactor;
        int catH = BITMAP_HEIGHT * ScaleFactor;
        MindPercept perc;
        memset(&perc, 0, sizeof(perc));
        perc.cursorX = ExternalPointerValid ? ExternalPointerX : RawMouseX;
        perc.cursorY = ExternalPointerValid ? ExternalPointerY : RawMouseY;
        perc.catX = NekoX;
        perc.catY = NekoY;
        perc.catW = catW;
        perc.catH = catH;
        perc.cursorDist = LastTargetDistance;
        perc.minDistance = MinDistance;
        perc.maxDistance = MaxDistance;
        perc.maxDistanceMode = MaxDistanceMode;
        perc.isMoving = (NekoState >= NEKO_U_MOVE && NekoState <= NEKO_DR_MOVE) ? 1 : 0;
        perc.isSleeping = (NekoState == NEKO_SLEEP) ? 1 : 0;
        perc.isGrooming = (NekoState == NEKO_JARE || NekoState == NEKO_KAKI) ? 1 : 0;
        perc.isHidden = IsHidden ? 1 : 0;
        perc.touchedCat = PendingMindTouch ? 1 : 0;
        perc.activeWindowChanged = PendingWindowNovelty ? 1 : 0;
        perc.nearWall = (NekoX <= DeskMinX + 12 || NekoX >= DeskMaxX - catW - 12
                         || NekoY <= DeskMinY + 12 || NekoY >= DeskMaxY - catH - 12) ? 1 : 0;
        perc.zoomiesAllowed = ZoomiesEnabled ? 1 : 0;
        perc.zoomiesMinSec = ZoomiesMinSec;
        perc.zoomiesMaxSec = ZoomiesMaxSec;
        perc.zoomiesDurationSec = ZoomiesDurationSec;
        perc.wanderAllowed = WanderEnabled ? 1 : 0;
        perc.toyActive = CatToy.active ? 1 : 0;
        if (CatToy.active) {
            double tcx, tcy;
            ToyGetCenter(&CatToy, ScaleFactor, &tcx, &tcy);
            perc.toyDist = hypot(tcx - ((double)NekoX + (double)catW * 0.5),
                                 tcy - ((double)NekoY + (double)catH * 0.5));
            perc.toySpeed = ToyGetSpeed(&CatToy);
            perc.toyHitByCursor = CatToy.justHitByCursor;
            perc.toyHitByCat = CatToy.justHitByCat;
            perc.toyJustSpawned = CatToy.justSpawned;
            perc.toyName = ToyTypeName(CatToy.type);
        }

        PendingMindTouch = False;
        PendingWindowNovelty = False;
        CatToy.justHitByCursor = 0;
        CatToy.justHitByCat = 0;
        CatToy.justSpawned = 0;

        CurrentMindDir = MindUpdate(&CatMind, &perc, dtSec);

        if (CurrentMindDir.wantPlayToy > 0 && NekoState == NEKO_SLEEP
            && CurrentMindDir.wakeFromSleep && !PersistentSleep && !IsHidden) {
            StartMoving(True);
        }

        if (CurrentMindDir.wantZoomies && !ZoomiesActive && !IsHidden) {
            StartZoomies();
        } else if (!CurrentMindDir.wantZoomies && ZoomiesActive) {
            ZoomiesActive = False;
            ZoomiesHasTarget = False;
            ZoomiesPawTicksLeft = 0;
            ScheduleNextZoomies();
            if (!IsHidden) {
                SetNekoState(NEKO_STOP);
            }
        }

        if (CurrentMindDir.wantExplore && !Wandering && !ZoomiesActive && !IsHidden) {
            Bool fromSleep = (NekoState == NEKO_SLEEP && CurrentMindDir.wakeFromSleep);
            Bool canStartExplore = (NekoState == NEKO_STOP || NekoState == NEKO_JARE || NekoState == NEKO_KAKI)
                || fromSleep;
            if (canStartExplore) {
                int tx = 0, ty = 0;
                if (PickWanderTarget(&tx, &ty)) {
                    WanderTargetX = tx;
                    WanderTargetY = ty;
                    Wandering = True;
                    StartMoving(fromSleep);
                }
            }
        }
    } else {
        LastMindUpdateUsec = nowUsec;
        CatToy.justHitByCursor = 0;
        CatToy.justHitByCat = 0;
        CatToy.justSpawned = 0;
        CurrentMindDir.speedMult = 1.0;
        CurrentMindDir.tempoMult = 1.0;
        CurrentMindDir.extraMinDist = 0;
        CurrentMindDir.stalkPause = 0;
        CurrentMindDir.playOrbitDir = 0;
        CurrentMindDir.wantAttention = 0;
        CurrentMindDir.wantExplore = 0;
        CurrentMindDir.wantZoomies = 0;
        CurrentMindDir.wantSleep = 0;
        CurrentMindDir.wakeFromSleep = 0;
        CurrentMindDir.wantGroom = 0;
        CurrentMindDir.alertTrigger = 0;
        CurrentMindDir.wantPlayToy = 0;
        CurrentMindDir.toyAimCursor = 0;
    }

    if (ZoomiesActive) {
        if (IsHidden || nowUsec >= ZoomiesEndUsec) {
            ZoomiesActive = False;
            ZoomiesHasTarget = False;
            ZoomiesPawTicksLeft = 0;
            ScheduleNextZoomies();
            if (!IsHidden) {
                SetNekoState(NEKO_STOP);
            }
        }
    } else if (!CatMind.cfg.enabled && ZoomiesEnabled && !IsHidden && NextZoomiesUsec > 0 && nowUsec >= NextZoomiesUsec) {
        StartZoomies();
    }

    CalcDxDy();
    UpdateHiddenState();

    DrawNeko(NekoX, NekoY, CurrentNekoAnimation());

    TickCount();

    if (ZoomiesActive) {
        switch (NekoState) {
        case NEKO_AWAKE:
            if (NekoStateCount >= 1) {
                NekoDirection();
            }
            break;
        case NEKO_U_MOVE:
        case NEKO_D_MOVE:
        case NEKO_L_MOVE:
        case NEKO_R_MOVE:
        case NEKO_UL_MOVE:
        case NEKO_UR_MOVE:
        case NEKO_DL_MOVE:
        case NEKO_DR_MOVE:
            NekoX += NekoMoveDx;
            NekoY += NekoMoveDy;
            if (IsWindowOver() && IsNekoDontMove()) {
                ZoomiesHasTarget = False;
                ZoomiesPawTicksLeft = 4 + (rand() % 4);
                SetNekoState(NEKO_STOP);
            } else {
                NekoDirection();
            }
            break;
        case NEKO_STOP:
            if (NekoMoveDx != 0 || NekoMoveDy != 0) {
                NekoDirection();
                break;
            }
            if (ZoomiesPawTicksLeft > 0) {
                if (NekoX <= DeskMinX + 4) {
                    SetNekoState(NEKO_L_TOGI);
                } else if (NekoX >= DeskMaxX - BITMAP_WIDTH * ScaleFactor - 4) {
                    SetNekoState(NEKO_R_TOGI);
                } else if (NekoY <= DeskMinY + 4) {
                    SetNekoState(NEKO_U_TOGI);
                } else if (NekoY >= DeskMaxY - BITMAP_HEIGHT * ScaleFactor - 4) {
                    SetNekoState(NEKO_D_TOGI);
                } else {
                    SetNekoState((rand() % 2 == 0) ? NEKO_JARE : NEKO_KAKI);
                }
            } else {
                ZoomiesHasTarget = False;
            }
            break;
        case NEKO_JARE:
        case NEKO_KAKI:
        case NEKO_U_TOGI:
        case NEKO_D_TOGI:
        case NEKO_L_TOGI:
        case NEKO_R_TOGI:
            if (NekoMoveDx != 0 || NekoMoveDy != 0) {
                ZoomiesPawTicksLeft = 0;
                NekoDirection();
                break;
            }
            if (ZoomiesPawTicksLeft > 0) {
                ZoomiesPawTicksLeft--;
            }
            if (ZoomiesPawTicksLeft <= 0 || NekoStateCount >= 5) {
                ZoomiesPawTicksLeft = 0;
                ZoomiesHasTarget = False;
                SetNekoState(NEKO_STOP);
            }
            break;
        default:
            /* Never yawn or sleep during zoomies! */
            ZoomiesPawTicksLeft = 0;
            SetNekoState(NEKO_AWAKE);
            break;
        }
        Interval();
        return;
    }

    switch (NekoState) {
    case NEKO_STOP:
        /* Sitting calmly: default awake idle state. */
        if (IsNekoMoveStart()) {
            StartMoving(False);
            break;
        }
        if (NekoStateCount < NEKO_STOP_TIME) {
            break;
        }
        if (NekoMoveDx < 0 && NekoX <= DeskMinX) {
            SetNekoState(NEKO_L_TOGI);
        } else if (NekoMoveDx > 0
                   && NekoX >= DeskMaxX - BITMAP_WIDTH * ScaleFactor) {
            SetNekoState(NEKO_R_TOGI);
        } else if ((NekoMoveDy < 0 && NekoY <= DeskMinY)
                   || (ToFocus && (theTarget != None || ExternalFocusValid) && NekoY > MouseY)){
            SetNekoState(NEKO_U_TOGI);
        } else if ((NekoMoveDy > 0
                    && NekoY >= DeskMaxY - BITMAP_HEIGHT * ScaleFactor)
                   || (ToFocus && (theTarget != None || ExternalFocusValid)
                       &&  NekoY < MouseY - BITMAP_HEIGHT * ScaleFactor)){
            SetNekoState(NEKO_D_TOGI);
        } else if (CatMind.cfg.enabled) {
            if (CurrentMindDir.wantSleep) {
                SetNekoState(NEKO_AKUBI);
            } else if (CurrentMindDir.wantGroom) {
                SetNekoState(NEKO_JARE);
            }
            /* Otherwise remain peacefully Sitting in NEKO_STOP. */
        } else {
            SetNekoState(NEKO_JARE);
        }
        break;
    case NEKO_JARE:
        if (IsNekoMoveStart()) {
            StartMoving(False);
            break;
        }
        if (NekoStateCount < NEKO_JARE_TIME) {
            break;
        }
        if (CatMind.cfg.enabled && !CurrentMindDir.wantGroom) {
            SetNekoState(NEKO_STOP);
            break;
        }
        SetNekoState(NEKO_KAKI);
        break;
    case NEKO_KAKI:
        if (IsNekoMoveStart()) {
            StartMoving(False);
            break;
        }
        if (NekoStateCount < NEKO_KAKI_TIME) {
            break;
        }
        if (CatMind.cfg.enabled) {
            if (CurrentMindDir.wantSleep) {
                SetNekoState(NEKO_AKUBI);
            } else if (CurrentMindDir.wantGroom) {
                SetNekoState(NEKO_JARE);
            } else {
                SetNekoState(NEKO_STOP);
            }
            break;
        }
        SetNekoState(NEKO_AKUBI);
        break;
    case NEKO_AKUBI:
        if (IsNekoMoveStart()) {
            StartMoving(False);
            break;
        }
        if (NekoStateCount < NEKO_AKUBI_TIME) {
            break;
        }
        SetNekoState(NEKO_SLEEP);
        break;
    case NEKO_SLEEP:
        if (IsNekoMoveStart()) {
            StartMoving(True);
            break;
        }
        if (WanderEnabled && !IsHidden && NextWanderUsec > 0
            && MonotonicUsec() >= NextWanderUsec) {
            int tx = 0, ty = 0;
            if (PickWanderTarget(&tx, &ty)) {
                WanderTargetX = tx;
                WanderTargetY = ty;
                Wandering = True;
                StartMoving(True);
            } else {
                ScheduleNextWander();
            }
        }
        break;
    case NEKO_AWAKE:
        if (NekoStateCount < NEKO_AWAKE_TIME) {
            break;
        }
        NekoDirection();        /* 猫が動く向きを求める */
        break;
    case NEKO_U_MOVE:
    case NEKO_D_MOVE:
    case NEKO_L_MOVE:
    case NEKO_R_MOVE:
    case NEKO_UL_MOVE:
    case NEKO_UR_MOVE:
    case NEKO_DL_MOVE:
    case NEKO_DR_MOVE:
        NekoX += NekoMoveDx;
        NekoY += NekoMoveDy;
        NekoDirection();
        if (IsWindowOver()) {
            if (IsNekoDontMove()) {
                SetNekoState(NEKO_STOP);
            }
        }
        break;
    case NEKO_U_TOGI:
    case NEKO_D_TOGI:
    case NEKO_L_TOGI:
    case NEKO_R_TOGI:
        if (IsNekoMoveStart()) {
            StartMoving(False);
            break;
        }
        if (NekoStateCount < NEKO_TOGI_TIME) {
            break;
        }
        if (CatMind.cfg.enabled && !CurrentMindDir.wantGroom) {
            SetNekoState(NEKO_STOP);
            break;
        }
        SetNekoState(NEKO_KAKI);
        break;
    default:
        /* Internal Error */
        SetNekoState(NEKO_STOP);
        break;
    }

    Interval();
}


/*
 *      キーイベント処理
 */

Bool
ProcessKeyPress(theKeyEvent)
    XKeyEvent   *theKeyEvent;
{
  int                   Length;
  int                   theKeyBufferMaxLen = AVAIL_KEYBUF;
  char          theKeyBuffer[AVAIL_KEYBUF + 1];
  KeySym                theKeySym;
  XComposeStatus        theComposeStatus;
  Bool          ReturnState;

  ReturnState = True;

  Length = XLookupString(theKeyEvent,
                         theKeyBuffer, theKeyBufferMaxLen,
                         &theKeySym, &theComposeStatus);

  if (Length > 0) {
    switch (theKeyBuffer[0]) {
    case 'q':
    case 'Q':
      if (theKeyEvent->state & Mod1Mask) { /* META (Alt) キー */
        ReturnState = False;
      }
      break;
    default:
      break;
    }
  }

  return(ReturnState);
}


/*
 *      イベント処理
 */

Bool
ProcessEvent()
{
#ifdef USE_WAYLAND
    if (UseWayland) {
        if (WaylandMonitorsDirty()) {
            RefreshMonitors();
            UpdateHiddenState();
        }
        return True;
    }
#endif

    XEvent      theEvent;
    Bool        ContinueState = True;

    while (XPending(theDisplay)) {
        XNextEvent(theDisplay,&theEvent);
        switch (theEvent.type) {
        case Expose:
            if (theEvent.xexpose.count == 0) {
                RedrawNeko();
            }
            break;
        case KeyPress:
            ContinueState = ProcessKeyPress(&theEvent);
            if (!ContinueState) {
                    return(ContinueState);
            }
            break;
        case VisibilityNotify:
            if (!IsHidden && RaiseWindowDelay==0) {
              XRaiseWindow(theDisplay,theWindow);
              RaiseWindowDelay=DEFAULT_RAISE_WAIT;
            }
            break;
        default:
            if (HasRandr && (theEvent.type == RandrEventBase + RRScreenChangeNotify
                             || theEvent.type == RandrEventBase + RRNotify)) {
                XRRUpdateConfiguration(&theEvent);
                RefreshMonitors();
                UpdateHiddenState();
            }
            break;
        }
    }

    return(ContinueState);
}


/*
 *      猫処理
 */

void
ProcessNeko()
{
  /* 猫の初期化 */

  NekoX = DeskMinX + ((int)WindowWidth - BITMAP_WIDTH * ScaleFactor) / 2;
  NekoY = DeskMinY + ((int)WindowHeight - BITMAP_HEIGHT * ScaleFactor) / 2;
  if (NekoX < DeskMinX) NekoX = DeskMinX;
  if (NekoY < DeskMinY) NekoY = DeskMinY;

  NekoLastX = NekoX;
  NekoLastY = NekoY;

  SetNekoState(NEKO_STOP);
  ScheduleNextZoomies();
  UpdateHiddenState();

  long long tickUsec = IntervalTime > 1000L ? (long long)IntervalTime : 1000L;
  long long nextTick = MonotonicUsec();
  long long nextToyTick = nextTick;

  /* メイン処理 */

  while (!GotQuitSignal) {
    if (PendingHideSignal == 1) {
      PendingHideSignal = 0;
      ManualHidden = True;
      UpdateHiddenState();
    } else if (PendingHideSignal == 2) {
      PendingHideSignal = 0;
      ManualHidden = False;
      UpdateHiddenState();
    }

    if (!ProcessEvent()) {
      break;
    }

    long long now = MonotonicUsec();
    Bool sleepForever = CanSleepCompletelyWhileHidden();

    if (!sleepForever && CatToy.active && now >= nextToyTick) {
      StepToyPhysics(now);
      long long toyStep = ToyIsMoving(&CatToy) ? 25000LL : 100000LL;
      nextToyTick = now + toyStep;
    }

    if (!sleepForever && now >= nextTick) {
      NekoThinkDraw();
      long long stepTick = tickUsec;
      if (ZoomiesActive) {
        stepTick = (tickUsec * 2) / 3;
        if (tickUsec >= 40000LL && stepTick < 40000LL) {
          stepTick = 40000LL;
        }
      } else if (CatMind.cfg.enabled) {
        stepTick = (long long)((double)tickUsec * CurrentMindDir.tempoMult);
        if (tickUsec >= 40000LL && stepTick < 40000LL) {
          stepTick = 40000LL;
        }
      }
      nextTick = now + stepTick;
      if (!ProcessEvent()) {
        break;
      }
      sleepForever = CanSleepCompletelyWhileHidden();
    }

    struct pollfd pfds[2 + MAX_CONTROL_CLIENTS];
    int nfds = 0;
    int dpyIdx = nfds++;
#ifdef USE_WAYLAND
    if (UseWayland) {
      if (!WaylandPreparePoll()) {
        break;
      }
      pfds[dpyIdx].fd = WaylandGetFd();
    } else
#endif
    {
      pfds[dpyIdx].fd = ConnectionNumber(theDisplay);
    }
    pfds[dpyIdx].events = POLLIN;
    pfds[dpyIdx].revents = 0;

    int listenIdx = -1;
    if (ControlListenFd >= 0) {
      listenIdx = nfds++;
      pfds[listenIdx].fd = ControlListenFd;
      pfds[listenIdx].events = POLLIN;
      pfds[listenIdx].revents = 0;
    }

    int clientStartIdx = nfds;
    for (int i = 0; i < MAX_CONTROL_CLIENTS; i++) {
      if (ControlClients[i].fd >= 0) {
        pfds[nfds].fd = ControlClients[i].fd;
        pfds[nfds].events = POLLIN;
        pfds[nfds].revents = 0;
        nfds++;
      }
    }

    int timeoutMs = -1;
    if (!sleepForever) {
      long long earliest = nextTick;
      if (CatToy.active && nextToyTick < earliest) {
        earliest = nextToyTick;
      }
      long long waitUsec = earliest - MonotonicUsec();
      if (waitUsec < 1000LL) {
        waitUsec = 1000LL;
      }
      timeoutMs = (int)((waitUsec + 999LL) / 1000LL);
    }

    int ret = poll(pfds, (nfds_t)nfds, timeoutMs);
#ifdef USE_WAYLAND
    if (UseWayland) {
      short rev = ret > 0 ? pfds[dpyIdx].revents : 0;
      if (!WaylandFinishPoll(rev)) {
        break;
      }
    }
#endif
    if (ret > 0) {
      ProcessControlEvents(pfds, listenIdx, clientStartIdx);
      if (sleepForever && !CanSleepCompletelyWhileHidden()) {
        nextTick = MonotonicUsec();
        nextToyTick = nextTick;
      } else if (CatToy.active && ToyIsMoving(&CatToy)) {
        long long wakeNow = MonotonicUsec();
        if (nextToyTick > wakeNow + 25000LL) {
          nextToyTick = wakeNow;
        }
      }
    }
  }
}

/*
 *      エラー処理
 */

int
NekoErrorHandler(dpy, err)
     Display            *dpy;
     XErrorEvent        *err;
{
  if ((err->error_code == BadWindow || err->error_code == BadDrawable)
      && (ToWindow || ToFocus || CheckingEwmh)) {
    return 0;
  }
  else {
    char msg[80];
    XGetErrorText(dpy, err->error_code, msg, 80);
    fprintf(stderr, "%s: Error and exit.\n%s\n", ProgramName, msg);
    exit(1);
  }
  return 0;
}


/*
 *      Usage
 */

char    *message[] = {
"",
"Options are:",
"-display <display>     : Neko appears on specified display.",
"-fg <color>            : Foreground color",
"-bg <color>            : Background color",
"-speed <dots>",
"-scale <scale>         : Nearest-neighbor integer scale factor (1-16)",
"-time <microseconds>",
"-idle <dots>",
"-min-distance <px>     : Minimum stop distance from cursor (0 = default).",
"-max-distance <px>     : Maximum distance threshold for chasing mode (0 = off).",
"-max-distance-mode <m> : Max distance behavior: off, comfort, attention, leash.",
"-persistent-sleep      : While sleeping, only wake when cursor passes over cat.",
"-translucency          : Enable translucent rendering (default).",
"-no-translucency       : Disable translucency (100% opaque).",
"-base-translucency <%> : Baseline translucency 0-100 (default 25).",
"-no-close-translucency : Disable close-range translucency boost.",
"-max-translucency <%>  : Maximum close-range translucency 0-100 (default 80).",
"-close-range <px>      : Distance within which max translucency applies (default 120).",
"-no-fade-start         : Disable smooth sigmoid ramp (step at close range).",
"-fade-start-range <px> : Distance where sigmoid fade toward max begins (default 360).",
"-wander                : Periodically wake from sleep and walk around (default).",
"-no-wander             : Disable periodic autonomous wandering.",
"-wander-min <sec>      : Minimum sleep seconds before wandering (default 30).",
"-wander-max <sec>      : Maximum sleep seconds before wandering (default 90).",
"-wander-radius <px>    : Max stroll distance in px (0 = anywhere on screen, default 450).",
"-zoomies               : Enable periodic vigorous zoomies bursts (default).",
"-no-zoomies            : Disable zoomies bursts.",
"-zoomies-min <sec>     : Minimum seconds between zoomies (default 900).",
"-zoomies-max <sec>     : Maximum seconds between zoomies (default 2700).",
"-zoomies-duration <s>  : Duration of each zoomies burst in seconds (default 15).",
"-mind                  : Enable affective cat mind simulation (default).",
"-no-mind               : Disable affective mind (classic deterministic behavior).",
"-mind-playfulness <%>  : Playfulness/energy trait 0-100 (default 55).",
"-mind-boldness <%>     : Boldness trait 0-100 (low = skittish, default 55).",
"-mind-sociability <%>  : Sociability/attention trait 0-100 (default 55).",
"-name <name>           : set window name of neko.",
"-towindow              : Neko chases selected window.",
"-toname <name>         : Neko chases specified window.",
"-tofocus               : Neko runs on top of focus window",
"-rv                    : Reverse video. (effects monochrome display only)",
"-noshape               : Disable XShape transparency mask.",
"-clickthrough          : Let mouse clicks pass through neko window.",
"-nocursor              : Do not override root window cursor.",
"-hide-on-fullscreen    : Automatically hide when fullscreen window is present.",
"-hide-any-monitor      : Hide when fullscreen is active on any monitor.",
"-start-hidden          : Start hidden until shown via control socket/SIGUSR2.",
"-control-socket <path> : Unix domain socket for live hide/show & fullscreen control.",
"-wayland               : Force native Wayland layer-shell backend.",
"-x11                   : Force legacy X11 backend.",
"-position <geometry>   : adjust position relative to mouse pointer.",
"-debug                 : puts you in synchronous mode.",
"-patchlevel            : print out your current patchlevel.",
NULL };

void
Usage()
{
  char  **mptr;
  int loop;

  mptr = message;
  fprintf(stderr, "Usage: %s [<options>]\n", ProgramName);
  while (*mptr) {
    fprintf(stderr,"%s\n", *mptr);
    mptr++;
  }
  for (loop=0;loop<BITMAPTYPES;loop++)
    fprintf(stderr,"-%s Use %s bitmaps\n",AnimalDefaultsDataTable[loop].name,AnimalDefaultsDataTable[loop].name);
}


/*
 *      オプションの理解
 */

Bool
GetArguments(argc, argv, theDisplayName)
    int         argc;
    char        *argv[];
    char        *theDisplayName;
{
  int           ArgCounter;
  int    result,foo,bar;
  extern int XOffset,YOffset;
  int loop,found=0;

  theDisplayName[0] = '\0';

  for (ArgCounter = 0; ArgCounter < argc; ArgCounter++) {

    if (strcmp(argv[ArgCounter], "-h") == 0
        || strcmp(argv[ArgCounter], "-help") == 0
        || strcmp(argv[ArgCounter], "--help") == 0) {
      Usage();
      exit(0);
    }
    if (strcmp(argv[ArgCounter], "-display") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        strcpy(theDisplayName, argv[ArgCounter]);
      } else {
        fprintf(stderr, "%s: -display option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-speed") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        NekoSpeed = atof(argv[ArgCounter]);
      } else {
        fprintf(stderr, "%s: -speed option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-scale") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        ScaleFactor = atoi(argv[ArgCounter]);
      } else {
        fprintf(stderr, "%s: -scale option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-time") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        IntervalTime = atol(argv[ArgCounter]);
      } else {
        fprintf(stderr, "%s: -time option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-idle") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        IdleSpace = atol(argv[ArgCounter]);
      } else {
        fprintf(stderr, "%s: -idle option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-min-distance") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        MinDistance = atoi(argv[ArgCounter]);
        if (MinDistance < 0) MinDistance = 0;
      } else {
        fprintf(stderr, "%s: -min-distance option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-max-distance") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        MaxDistance = atoi(argv[ArgCounter]);
        if (MaxDistance < 0) MaxDistance = 0;
      } else {
        fprintf(stderr, "%s: -max-distance option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-max-distance-mode") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        MaxDistanceMode = ParseMaxDistanceMode(argv[ArgCounter]);
      } else {
        fprintf(stderr, "%s: -max-distance-mode option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-persistent-sleep") == 0) {
      PersistentSleep = True;
    }
    else if (strcmp(argv[ArgCounter], "-translucency") == 0) {
      TranslucencyEnabled = True;
    }
    else if (strcmp(argv[ArgCounter], "-no-translucency") == 0) {
      TranslucencyEnabled = False;
    }
    else if (strcmp(argv[ArgCounter], "-base-translucency") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        BaseTranslucency = ClampInt(atoi(argv[ArgCounter]), 0, 100);
      } else {
        fprintf(stderr, "%s: -base-translucency option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-no-close-translucency") == 0) {
      CloseTranslucencyEnabled = False;
    }
    else if (strcmp(argv[ArgCounter], "-max-translucency") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        MaxTranslucency = ClampInt(atoi(argv[ArgCounter]), 0, 100);
      } else {
        fprintf(stderr, "%s: -max-translucency option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-close-range") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        CloseRange = ClampInt(atoi(argv[ArgCounter]), 0, 5000);
      } else {
        fprintf(stderr, "%s: -close-range option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-no-fade-start") == 0) {
      FadeStartEnabled = False;
    }
    else if (strcmp(argv[ArgCounter], "-fade-start-range") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        FadeStartRange = ClampInt(atoi(argv[ArgCounter]), 0, 5000);
      } else {
        fprintf(stderr, "%s: -fade-start-range option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-wander") == 0) {
      WanderEnabled = True;
    }
    else if (strcmp(argv[ArgCounter], "-no-wander") == 0) {
      WanderEnabled = False;
    }
    else if (strcmp(argv[ArgCounter], "-wander-min") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        WanderMinSec = ClampInt(atoi(argv[ArgCounter]), 1, 86400);
      } else {
        fprintf(stderr, "%s: -wander-min option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-wander-max") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        WanderMaxSec = ClampInt(atoi(argv[ArgCounter]), 1, 86400);
      } else {
        fprintf(stderr, "%s: -wander-max option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-wander-radius") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        WanderRadius = ClampInt(atoi(argv[ArgCounter]), 0, 10000);
      } else {
        fprintf(stderr, "%s: -wander-radius option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-zoomies") == 0) {
      ZoomiesEnabled = True;
    }
    else if (strcmp(argv[ArgCounter], "-no-zoomies") == 0) {
      ZoomiesEnabled = False;
    }
    else if (strcmp(argv[ArgCounter], "-zoomies-min") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        ZoomiesMinSec = ClampInt(atoi(argv[ArgCounter]), 1, 86400);
      } else {
        fprintf(stderr, "%s: -zoomies-min option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-zoomies-max") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        ZoomiesMaxSec = ClampInt(atoi(argv[ArgCounter]), 1, 86400);
      } else {
        fprintf(stderr, "%s: -zoomies-max option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-zoomies-duration") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        ZoomiesDurationSec = ClampInt(atoi(argv[ArgCounter]), 1, 600);
      } else {
        fprintf(stderr, "%s: -zoomies-duration option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-mind") == 0) {
      CatMind.cfg.enabled = 1;
    }
    else if (strcmp(argv[ArgCounter], "-no-mind") == 0) {
      CatMind.cfg.enabled = 0;
    }
    else if (strcmp(argv[ArgCounter], "-mind-playfulness") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        CatMind.cfg.playfulness = (double)ClampInt(atoi(argv[ArgCounter]), 0, 100) / 100.0;
      } else {
        fprintf(stderr, "%s: -mind-playfulness option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-mind-boldness") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        CatMind.cfg.boldness = (double)ClampInt(atoi(argv[ArgCounter]), 0, 100) / 100.0;
      } else {
        fprintf(stderr, "%s: -mind-boldness option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-mind-sociability") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        CatMind.cfg.sociability = (double)ClampInt(atoi(argv[ArgCounter]), 0, 100) / 100.0;
      } else {
        fprintf(stderr, "%s: -mind-sociability option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-mind-energy") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        CatMind.cfg.energetic = (double)ClampInt(atoi(argv[ArgCounter]), 0, 100) / 100.0;
      } else {
        fprintf(stderr, "%s: -mind-energy option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-toys") == 0) {
      CatToy.cfg.enabled = 1;
    }
    else if (strcmp(argv[ArgCounter], "-no-toys") == 0) {
      CatToy.cfg.enabled = 0;
    }
    else if (strcmp(argv[ArgCounter], "-toys-min") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        CatToy.cfg.minIntervalSec = ClampInt(atoi(argv[ArgCounter]), 10, 86400);
      } else {
        fprintf(stderr, "%s: -toys-min option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-toys-max") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        CatToy.cfg.maxIntervalSec = ClampInt(atoi(argv[ArgCounter]), 10, 86400);
      } else {
        fprintf(stderr, "%s: -toys-max option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-toys-duration") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        CatToy.cfg.lifetimeSec = ClampInt(atoi(argv[ArgCounter]), 10, 3600);
      } else {
        fprintf(stderr, "%s: -toys-duration option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-name") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        WindowName = argv[ArgCounter];
      } else {
        fprintf(stderr, "%s: -name option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-towindow") == 0) {
      ToWindow = True;
      ToFocus = False;
    }
    else if (strcmp(argv[ArgCounter], "-toname") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        TargetName = argv[ArgCounter];
        ToWindow = True;
        ToFocus = False;
      } else {
        fprintf(stderr, "%s: -toname option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-tofocus") == 0) {
      ToFocus = True;
      ToWindow = False;
    }
    else if ((strcmp(argv[ArgCounter], "-fg") == 0) ||
             (strcmp(argv[ArgCounter], "-foreground") == 0)) {
      ArgCounter++;
      Foreground = argv[ArgCounter];
             }
    else if ((strcmp(argv[ArgCounter], "-bg") == 0) ||
             (strcmp(argv[ArgCounter], "-background") == 0)) {
      ArgCounter++;
      Background = argv[ArgCounter];
             }
    else if (strcmp(argv[ArgCounter], "-rv") == 0) {
      ReverseVideo = True;
    }
    else if (strcmp(argv[ArgCounter], "-noshape") == 0) {
      NoShape = True;
    }
    else if (strcmp(argv[ArgCounter], "-clickthrough") == 0) {
      ClickThrough = True;
    }
    else if (strcmp(argv[ArgCounter], "-nocursor") == 0) {
      NoCursor = True;
    }
    else if (strcmp(argv[ArgCounter], "-hide-on-fullscreen") == 0) {
      HideOnFullscreen = True;
    }
    else if (strcmp(argv[ArgCounter], "-hide-any-monitor") == 0) {
      HideAnyMonitor = True;
    }
    else if (strcmp(argv[ArgCounter], "-start-hidden") == 0) {
      ManualHidden = True;
    }
    else if (strcmp(argv[ArgCounter], "-wayland") == 0) {
      ForceBackend = 1;
    }
    else if (strcmp(argv[ArgCounter], "-x11") == 0) {
      ForceBackend = 2;
    }
    else if (strcmp(argv[ArgCounter], "-control-socket") == 0) {
      ArgCounter++;
      if (ArgCounter < argc) {
        ControlSocketPath = argv[ArgCounter];
      } else {
        fprintf(stderr, "%s: -control-socket option error.\n", ProgramName);
        exit(1);
      }
    }
    else if (strcmp(argv[ArgCounter], "-position") == 0) {
      ArgCounter++;
      result=XParseGeometry(argv[ArgCounter],&XOffset,&YOffset,&foo,&bar);
    }
    else if (strcmp(argv[ArgCounter], "-debug") ==0) {
      Synchronous = True;
    }
    else if (strcmp(argv[ArgCounter], "-patchlevel") == 0) {
      fprintf(stderr,"Patchlevel :%s\n",PATCHLEVEL);
    }
    else {
      char *av = argv[ArgCounter] + 1;
      if (strcmp(av, "bsd") == 0)
        av = "bsd_daemon";
      for (loop=0;loop<BITMAPTYPES;loop++) {
        if (strcmp(av,AnimalDefaultsDataTable[loop].name)==0)
          {NekoMoyou = loop;found=1;}
      }
      if (!found) {
        fprintf(stderr,
                "%s: Unknown option \"%s\".\n", ProgramName,
                argv[ArgCounter]);
        Usage();
        exit(1);
      }
    }
  }

  if (strlen(theDisplayName) < 1) {
    theDisplayName = NULL;
  }
}


/*
 *      メイン関数
 */

int
main(argc, argv)
    int         argc;
    char        *argv[];
{
  char  theDisplayName[MAXDISPLAYNAME];

  ProgramName = argv[0];
  srand((unsigned int)(time(NULL) ^ getpid()));
  MindInit(&CatMind);
  ToyInit(&CatToy);

  argc--;
  argv++;

  GetArguments(argc, argv, theDisplayName);
  ToySetConfig(&CatToy, CatToy.cfg.enabled,
               CatToy.cfg.minIntervalSec, CatToy.cfg.maxIntervalSec,
               CatToy.cfg.lifetimeSec);

  XSetErrorHandler(NekoErrorHandler);

  InitScreen(theDisplayName);
  InitControlSocket();

  signal(SIGPIPE, SIG_IGN);
  signal(SIGINT, HandleQuitSignal);
  signal(SIGTERM, HandleQuitSignal);
  signal(SIGQUIT, HandleQuitSignal);
  signal(SIGUSR1, HandleHideSignal);
  signal(SIGUSR2, HandleHideSignal);

  SinPiPer8Times3 = sin(PI_PER8 * (double)3);
  SinPiPer8 = sin(PI_PER8);

  ProcessNeko();

  RestoreCursor();
  return 0;
}
