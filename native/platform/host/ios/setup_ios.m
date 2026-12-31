/* setup_ios.m: the first launch's screens on the iPhone and iPad (UIKit), over the game's own; the work is setup/setup.c.
 *
 *   1 the image of the player's disc, chosen in the system's file browser (Files, iCloud Drive), checked by MD5
 *   2 the data made from it, with progress
 *   3 ready: the image can be put away; Play
 *
 * After an update there is only 2, and the game starts by itself. The game's thread waits in host_setup meanwhile. The
 * image is read where it is, not copied. The data is in the app's Application Support, left out of the device's backups,
 * which the saves beside it are in. */
#import <UIKit/UIKit.h>
#import <UniformTypeIdentifiers/UniformTypeIdentifiers.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include "host/host.h"
#include "setup.h"

const char *setup_beside(void) { return NULL; }
const char *setup_home(void) { return host_save_dir(); }

@interface RrSetupController : UIViewController <UIDocumentPickerDelegate>
@property int why;
@property (copy) void (^over)(int ok);
- (void)done:(int)ok error:(NSString *)err;
- (NSURL *)disc;
- (void)give:(NSString *)path;
@end

static volatile int g_cancel, g_drop;           /* stop the work; stop a check whose answer is not wanted */

static void progress(void *ctx, double f, const char *s);

/* does what is to be done with a file of another app's, or of iCloud's, which fetches it first; nil: with none */
static void reading(NSURL *file, void (^todo)(const char *path))
{
    BOOL opened;
    if (!file) {
        todo(NULL);
        return;
    }
    opened = [file startAccessingSecurityScopedResource];
    [[NSFileCoordinator new] coordinateReadingItemAtURL:file options:NSFileCoordinatorReadingWithoutChanges error:NULL
                                             byAccessor:^(NSURL *at) { todo(at.fileSystemRepresentation); }];
    if (opened)
        [file stopAccessingSecurityScopedResource];
}

static void *work_main(void *arg)
{
    RrSetupController *me = (__bridge_transfer RrSetupController *)arg;
    @autoreleasepool {
        char *err = calloc(1, 1024);
        __block int ok = 0;
        snprintf(err, 1024, "The disc image could not be opened.");
        reading(me.why == SETUP_ASK ? me.disc : nil, ^(const char *path) {
            ok = setup_work(me.why, path, progress, (__bridge void *)me, &g_cancel, err, 1024);
        });
        NSString *said = @(err);
        int made = ok;
        free(err);
        dispatch_async(dispatch_get_main_queue(), ^{ [me done:made error:said]; });
    }
    return NULL;
}

@implementation RrSetupController {
    UIStackView *_page;
    UILabel *_line, *_status;
    UIProgressView *_bar;
    UIButton *_go, *_stop;
    NSURL *_file;
    int _ok, _asked;                            /* _asked: the check that counts, by number */
    UIBackgroundTaskIdentifier _task;
}

static void progress(void *ctx, double f, const char *s)
{
    RrSetupController *me = (__bridge RrSetupController *)ctx;
    NSString *said = s ? @(s) : nil;
    dispatch_async(dispatch_get_main_queue(), ^{
        [me->_bar setProgress:(float)f animated:NO];
        if (said && !g_cancel)
            me->_status.text = said;
    });
}

- (NSURL *)disc { return _file; }

/* one named beforehand (setup.h) */
- (void)give:(NSString *)path { _file = [NSURL fileURLWithPath:path]; }

- (void)viewDidLoad
{
    UIScrollView *scroll = [UIScrollView new];
    UILayoutGuide *safe, *in;
    [super viewDidLoad];
    self.overrideUserInterfaceStyle = UIUserInterfaceStyleDark;
    self.view.backgroundColor = UIColor.systemBackgroundColor;
    _page = [UIStackView new];
    _page.axis = UILayoutConstraintAxisVertical;
    _page.spacing = 12;
    scroll.translatesAutoresizingMaskIntoConstraints = NO;
    _page.translatesAutoresizingMaskIntoConstraints = NO;
    [self.view addSubview:scroll];
    [scroll addSubview:_page];
    safe = self.view.safeAreaLayoutGuide;
    in = scroll.contentLayoutGuide;
    NSLayoutConstraint *wide = [_page.widthAnchor constraintEqualToAnchor:scroll.frameLayoutGuide.widthAnchor constant:-48];
    wide.priority = 999;        /* (a tablet's page is no wider than a page) */
    [NSLayoutConstraint activateConstraints:@[
        [scroll.topAnchor constraintEqualToAnchor:safe.topAnchor], [scroll.bottomAnchor constraintEqualToAnchor:safe.bottomAnchor],
        [scroll.leadingAnchor constraintEqualToAnchor:safe.leadingAnchor], [scroll.trailingAnchor constraintEqualToAnchor:safe.trailingAnchor],
        [_page.topAnchor constraintEqualToAnchor:in.topAnchor constant:24], [_page.bottomAnchor constraintEqualToAnchor:in.bottomAnchor constant:-24],
        [_page.centerXAnchor constraintEqualToAnchor:scroll.frameLayoutGuide.centerXAnchor],
        [in.widthAnchor constraintEqualToAnchor:scroll.frameLayoutGuide.widthAnchor],
        wide, [_page.widthAnchor constraintLessThanOrEqualToAnchor:scroll.frameLayoutGuide.widthAnchor constant:-48], [_page.widthAnchor constraintLessThanOrEqualToConstant:620],
    ]];
    if (self.why == SETUP_ASK)
        [self ask];
    else
        [self work];
}

- (UILabel *)label:(NSString *)s style:(UIFontTextStyle)style bold:(BOOL)bold
{
    UILabel *t = [UILabel new];
    UIFont *f = [UIFont preferredFontForTextStyle:style];
    t.font = bold ? [UIFont boldSystemFontOfSize:f.pointSize] : f;
    t.numberOfLines = 0;
    t.text = s;
    [_page addArrangedSubview:t];
    return t;
}

- (UILabel *)mono:(NSString *)s
{
    UILabel *t = [self label:s style:UIFontTextStyleCaption1 bold:NO];
    t.font = [UIFont monospacedSystemFontOfSize:t.font.pointSize weight:UIFontWeightRegular];
    t.textColor = UIColor.secondaryLabelColor;
    return t;
}

- (UIButton *)button:(NSString *)s main:(BOOL)main action:(SEL)a
{
    UIButtonConfiguration *c = main ? [UIButtonConfiguration filledButtonConfiguration] : [UIButtonConfiguration grayButtonConfiguration];
    UIButton *b;
    c.title = s;
    b = [UIButton buttonWithConfiguration:c primaryAction:nil];
    [b addTarget:self action:a forControlEvents:UIControlEventPrimaryActionTriggered];
    return b;
}

/* a button of the page's own, at its right */
- (UIButton *)last:(NSString *)s main:(BOOL)main action:(SEL)a
{
    UIButton *b = [self button:s main:main action:a];
    UIStackView *row = [[UIStackView alloc] initWithArrangedSubviews:@[ [UIView new], b ]];
    [_page addArrangedSubview:row];
    return b;
}

- (void)clear
{
    for (UIView *v in _page.arrangedSubviews)
        [v removeFromSuperview];
    _line = nil;
    _bar = nil;
    _status = nil;
    _go = _stop = nil;
}

/* ---- 1: the disc ---- */
- (void)ask
{
    UILabel *t;
    UIButton *b;
    UIStackView *row;
    self.why = SETUP_ASK;
    [self clear];
    [self label:@SETUP_ASK_TITLE style:UIFontTextStyleTitle1 bold:YES];
    [self label:@SETUP_ASK_TEXT style:UIFontTextStyleBody bold:NO];
    t = [self label:@SETUP_DISC_TITLE style:UIFontTextStyleBody bold:YES];
    b = [self button:@"Choose..." main:NO action:@selector(choose:)];
    [b setContentHuggingPriority:UILayoutPriorityRequired forAxis:UILayoutConstraintAxisHorizontal];
    [b setContentCompressionResistancePriority:UILayoutPriorityRequired forAxis:UILayoutConstraintAxisHorizontal];
    [t removeFromSuperview];
    row = [[UIStackView alloc] initWithArrangedSubviews:@[ t, b ]];
    row.spacing = 8;
    row.alignment = UIStackViewAlignmentCenter;
    [_page addArrangedSubview:row];
    [self mono:@"Expected MD5\n" SETUP_DISC_MD5];
    _line = [self mono:@"No file chosen"];
    _go = [self last:@"Set Up" main:YES action:@selector(setUp)];
    _go.enabled = NO;
    if (_file)
        [self check:_file];
}

- (void)choose:(UIButton *)b
{
    UIDocumentPickerViewController *p = [[UIDocumentPickerViewController alloc] initForOpeningContentTypes:@[ UTTypeItem ] asCopy:NO];
    (void)b;
    p.delegate = self;
    [self presentViewController:p animated:YES completion:nil];
}

- (void)documentPicker:(UIDocumentPickerViewController *)p didPickDocumentsAtURLs:(NSArray<NSURL *> *)urls
{
    (void)p;
    if (urls.count)
        [self check:urls[0]];
}

- (void)said:(NSString *)s number:(int)n
{
    if (n == _asked)
        _line.text = s;
}

typedef struct shown { void *me, *name; int number, percent; } shown;
static void checking(void *ctx, double f, const char *s)
{
    shown *c = ctx;
    int now = (int)(f * 100), n = c->number;
    RrSetupController *me = (__bridge RrSetupController *)c->me;
    (void)s;
    if (now == c->percent)
        return;
    c->percent = now;
    NSString *t = [NSString stringWithFormat:@"%@\nChecking, %d%%", (__bridge NSString *)c->name, now];
    dispatch_async(dispatch_get_main_queue(), ^{ [me said:t number:n]; });
}

- (void)check:(NSURL *)file
{
    static dispatch_queue_t queue;              /* one after another: the one before is stopped */
    int asked = ++_asked;
    NSString *name = file.lastPathComponent;
    if (!queue)
        queue = dispatch_queue_create("setup.check", DISPATCH_QUEUE_SERIAL);
    g_drop = 1;
    _file = file;
    _ok = 0;
    _line.text = [name stringByAppendingString:@"\nChecking"];
    _line.textColor = UIColor.secondaryLabelColor;
    _go.enabled = NO;
    dispatch_async(queue, ^{
        __block setup_check c;
        __block BOOL wanted;
        dispatch_sync(dispatch_get_main_queue(), ^{
            wanted = asked == self->_asked;
            if (wanted)
                g_drop = 0;
        });
        if (!wanted)
            return;
        memset(&c, 0, sizeof c);
        snprintf(c.note, sizeof c.note, "The file could not be opened.");
        reading(file, ^(const char *path) {
            shown s = { (__bridge void *)self, (__bridge void *)name, asked, -1 };
            setup_check_disc(path, &c, checking, &s, &g_drop);
        });
        NSString *said = [NSString stringWithFormat:@"%@\nYour file's MD5\n%s\n%@\n%s", name, c.md5,
                                                    c.match ? @"✓ matches" : @"✗ does not match", c.note];
        int ok = c.ok;
        dispatch_async(dispatch_get_main_queue(), ^{
            if (self->_asked != asked)          /* (another was chosen since) */
                return;
            self->_ok = ok;
            self->_line.text = said;
            self->_line.textColor = ok ? UIColor.systemGreenColor : UIColor.systemRedColor;
            self->_go.enabled = ok != 0;
            if (ok && getenv("RR_SNAPSHOT"))    /* (a scripted run) */
                [self setUp];
        });
    });
}

/* ---- 2: the data ---- */
- (void)setUp { [self work]; }

- (void)work
{
    pthread_attr_t a;
    pthread_t t;
    [self clear];
    [self label:self.why == SETUP_ASK ? @SETUP_WORK_TITLE : @SETUP_AGAIN_TITLE style:UIFontTextStyleTitle1 bold:YES];
    _bar = [[UIProgressView alloc] initWithProgressViewStyle:UIProgressViewStyleDefault];
    [_page addArrangedSubview:_bar];
    _status = [self label:@"Starting" style:UIFontTextStyleBody bold:NO];
    [self label:@"Keep the app open until this is done." style:UIFontTextStyleBody bold:NO];
    if (self.why == SETUP_ASK)
        _stop = [self last:@"Cancel" main:NO action:@selector(stop)];
    g_cancel = 0;
    UIApplication.sharedApplication.idleTimerDisabled = YES;
    [self awake];
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, SETUP_STACK);
    pthread_attr_setdetachstate(&a, PTHREAD_CREATE_DETACHED);
    pthread_create(&t, &a, work_main, (__bridge_retained void *)self);
    pthread_attr_destroy(&a);
}

/* time to go on for a while when the player looks at another app; the system stops the app after it, and the work goes on
   when the player is back */
- (void)awake
{
    _task = [UIApplication.sharedApplication beginBackgroundTaskWithName:@"setup" expirationHandler:^{ [self asleep]; }];
}

- (void)asleep
{
    if (_task != UIBackgroundTaskInvalid)
        [UIApplication.sharedApplication endBackgroundTask:_task];
    _task = UIBackgroundTaskInvalid;
}

- (void)stop
{
    g_cancel = 1;
    _stop.enabled = NO;
    _status.text = @"Stopping...";
}

/* ---- 3: the result ---- */
- (void)done:(int)ok error:(NSString *)err
{
    [self asleep];
    if (!ok && g_cancel) {
        [self ask];
        return;
    }
    if (!ok) {
        [self clear];
        [self label:@SETUP_FAIL_TITLE style:UIFontTextStyleTitle1 bold:YES];
        [self label:err style:UIFontTextStyleBody bold:NO].textColor = UIColor.systemRedColor;
        [self last:self.why == SETUP_ASK ? @"Back" : @"Choose Disc Image" main:YES action:@selector(ask)];
        return;
    }
    [[NSURL fileURLWithPath:@(setup_data_dir())] setResourceValue:@YES forKey:NSURLIsExcludedFromBackupKey error:NULL];
    if (self.why != SETUP_ASK) {
        self.over(1);
        return;
    }
    [self clear];
    [self label:@SETUP_DONE_TITLE style:UIFontTextStyleTitle1 bold:YES];
    [self label:@SETUP_DONE_TEXT style:UIFontTextStyleBody bold:YES];
    [self label:@"Updates of the app do not need it either. Keep a copy somewhere: the game's data and your saves are inside the app, so "
                @"deleting the app deletes them, and you would need the disc image again." style:UIFontTextStyleBody bold:NO];
    [self last:@"Play" main:YES action:@selector(play)];
}

- (void)play { self.over(1); }
- (BOOL)prefersStatusBarHidden { return YES; }
@end

int host_setup(int why)
{
    dispatch_semaphore_t over = dispatch_semaphore_create(0);
    __block int result = 0;
    dispatch_async(dispatch_get_main_queue(), ^{
        UIWindowScene *scene = nil;
        UIWindow *w = nil;
        RrSetupController *c = [RrSetupController new];
        for (UIScene *s in UIApplication.sharedApplication.connectedScenes)
            if ([s isKindOfClass:[UIWindowScene class]])
                scene = (UIWindowScene *)s;
        w = scene.windows.firstObject;
        c.why = why;
        c.modalPresentationStyle = UIModalPresentationFullScreen;
        if (setup_given)
            [c give:@(setup_given)];
        c.over = ^(int ok) {
            [w.rootViewController dismissViewControllerAnimated:NO completion:^{
                [w.rootViewController becomeFirstResponder];    /* (the keyboard is the game's again) */
                result = ok;
                dispatch_semaphore_signal(over);
            }];
        };
        [w.rootViewController presentViewController:c animated:NO completion:nil];
    });
    dispatch_semaphore_wait(over, DISPATCH_TIME_FOREVER);
    return result;
}
