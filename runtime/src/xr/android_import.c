/*
 * The Quest app's first-launch import (quest/common: GameImport.java): the
 * one file the player has, the Batocera SquashFS image, unpacked into a
 * folder with the portable reader the Windows and Steam Frame releases use
 * (squashfs_import.c, its POSIX host squashfs_unpack.c). The Java side finds
 * the file and checks both SHA-256s; it calls this on its own thread, before
 * SDL_main starts.
 *
 * Also built for the desktop JVM (tests/quest_import_test.sh) to run the
 * same Java and C off the headset.
 */
#include <jni.h>
#include <stdio.h>

#include "squashfs_import.h"

/* static native String nativeUnpack(String image, String folder):
 * null when done, else why not */
JNIEXPORT jstring JNICALL
Java_org_chihirorecomp_GameImport_nativeUnpack(JNIEnv *env, jclass cls, jstring image, jstring folder)
{
    const char *img = (*env)->GetStringUTFChars(env, image, NULL);
    const char *dir = (*env)->GetStringUTFChars(env, folder, NULL);
    char err[512] = "";
    int ok = img && dir && squashfs_unpack_file(img, dir, err, sizeof err);

    (void)cls;
    if (img)
        (*env)->ReleaseStringUTFChars(env, image, img);
    if (dir)
        (*env)->ReleaseStringUTFChars(env, folder, dir);
    return ok ? NULL : (*env)->NewStringUTF(env, err[0] ? err : "could not unpack");
}
