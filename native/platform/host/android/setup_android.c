/* setup_android.c: the first launch's work (setup/setup.c) for LaunchActivity.java and SetupActivity.java, which have the
 * screens and run it in a process of its own. The data is in the app's files that are left out of backups
 * (getNoBackupFilesDir), so that the saves, which are in its other files, still fit in one. */
#include <jni.h>
#include <stdio.h>
#include <string.h>
#include "host/host.h"
#include "setup.h"

#define JAVA(ret, name) JNIEXPORT ret JNICALL Java_com_strutb_ridgeracer_##name

static char s_home[1024];

const char *setup_beside(void) { return NULL; }

const char *setup_home(void)
{
    if (!s_home[0]) {                           /* the game's own process: beside its files, as the system has it */
        char up[1000];
        setup_dirname(up, sizeof up, host_save_dir());
        snprintf(s_home, sizeof s_home, "%s/no_backup", up);
    }
    return s_home;
}

/* The game was started without its data being as it should: LaunchActivity sees to that, but the system can bring the game
 * back by itself after an update, and the data can be damaged. The next start has the screens for it */
int host_setup(int why)
{
    host_message_box(why == SETUP_ASK ? "The game's data is not on this device. Start the game again: it asks for your disc image."
                     : "The game's data has to be made again. Start the game again: it is done then.", SETUP_PRODUCT);
    return 0;
}

static void take(JNIEnv *env, jstring j, char *out, size_t n)
{
    const char *s = j ? (*env)->GetStringUTFChars(env, j, NULL) : NULL;
    snprintf(out, n, "%s", s ? s : "");
    if (s)
        (*env)->ReleaseStringUTFChars(env, j, s);
}

/* what is to be done (setup.h: SETUP_ASK...); home is the app's folder for such files */
JAVA(jint, LaunchActivity_look)(JNIEnv *env, jclass cls, jstring home)
{
    (void)cls;
    take(env, home, s_home, sizeof s_home);
    return setup_look();
}

/* the pages' words, the same as on the other systems */
JAVA(jobjectArray, SetupActivity_words)(JNIEnv *env, jclass cls)
{
    static const char *const k[] = { SETUP_ASK_TITLE, SETUP_ASK_TEXT, SETUP_WORK_TITLE, SETUP_AGAIN_TITLE, SETUP_DONE_TITLE, SETUP_DONE_TEXT,
                                     SETUP_FAIL_TITLE, SETUP_DISC_TITLE, SETUP_DISC_MD5 };
    int i, n = (int)(sizeof k / sizeof *k);
    jobjectArray a = (*env)->NewObjectArray(env, n, (*env)->FindClass(env, "java/lang/String"), NULL);
    (void)cls;
    for (i = 0; i < n; i++)
        (*env)->SetObjectArrayElement(env, a, i, (*env)->NewStringUTF(env, k[i]));
    return a;
}

typedef struct told { JNIEnv *env; jclass cls; jmethodID m; int percent; } told;

static void checking(void *ctx, double f, const char *s)
{
    told *t = (told *)ctx;
    int now = (int)(f * 100);
    (void)s;
    if (now != t->percent)
        (*t->env)->CallStaticVoidMethod(t->env, t->cls, t->m, (jint)now);
    t->percent = now;
}

static volatile int s_cancel, s_drop;           /* stop the work; stop a check whose answer is not wanted */
JAVA(void, SetupActivity_drop)(JNIEnv *env, jclass cls, jboolean on) { (void)env, (void)cls; s_drop = on; }

/* on a thread of SETUP_STACK: { "1" when it can be used, "1" when its MD5 is the one expected, that MD5, a note } */
JAVA(jobjectArray, SetupActivity_check)(JNIEnv *env, jclass cls, jstring path)
{
    setup_check c;
    char p[64];
    jobjectArray a = (*env)->NewObjectArray(env, 4, (*env)->FindClass(env, "java/lang/String"), NULL);
    told t = { env, cls, (*env)->GetStaticMethodID(env, cls, "checking", "(I)V"), -1 };
    take(env, path, p, sizeof p);
    setup_check_disc(p, &c, checking, &t, &s_drop);
    (*env)->SetObjectArrayElement(env, a, 0, (*env)->NewStringUTF(env, c.ok ? "1" : "0"));
    (*env)->SetObjectArrayElement(env, a, 1, (*env)->NewStringUTF(env, c.match ? "1" : "0"));
    (*env)->SetObjectArrayElement(env, a, 2, (*env)->NewStringUTF(env, c.md5));
    (*env)->SetObjectArrayElement(env, a, 3, (*env)->NewStringUTF(env, c.note));
    return a;
}

static void progress(void *ctx, double f, const char *s)
{
    told *t = (told *)ctx;
    jstring j = s ? (*t->env)->NewStringUTF(t->env, s) : NULL;
    (*t->env)->CallStaticVoidMethod(t->env, t->cls, t->m, (jdouble)f, j);
    if (j)
        (*t->env)->DeleteLocalRef(t->env, j);
}

JAVA(void, SetupActivity_cancel)(JNIEnv *env, jclass cls) { (void)env, (void)cls; s_cancel = 1; }

/* on a thread of SETUP_STACK; null when done, else why not. disc: "fd:12", for SETUP_ASK */
JAVA(jstring, SetupActivity_run)(JNIEnv *env, jclass cls, jint why, jstring disc)
{
    char f[64], err[1024];
    told t = { env, cls, (*env)->GetStaticMethodID(env, cls, "progress", "(DLjava/lang/String;)V"), 0 };
    take(env, disc, f, sizeof f);
    s_cancel = 0;
    return setup_work(why, f, progress, &t, &s_cancel, err, sizeof err) ? NULL : (*env)->NewStringUTF(env, err);
}
