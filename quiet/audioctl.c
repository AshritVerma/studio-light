/*
 * audioctl: list output devices and mute/unmute any of them, not just the default one.
 *
 *   audioctl list                 one line per output device: NAME<TAB>muted(0/1/-)<TAB>volume(0-1 or -)
 *   audioctl mute NAME            mute NAME (or, if it has no mute control, set its volume to 0)
 *   audioctl unmute NAME          unmute NAME
 *   audioctl volume NAME VALUE    set NAME's output volume (0-1) on every channel that has one
 *
 * Build: xcrun clang -O2 -Wall -framework CoreAudio -framework CoreFoundation -o audioctl audioctl.c
 */
#include <CoreAudio/CoreAudio.h>
#include <CoreFoundation/CoreFoundation.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static AudioObjectPropertyAddress addr(AudioObjectPropertySelector s, AudioObjectPropertyScope sc, UInt32 el) {
    AudioObjectPropertyAddress a = {s, sc, el};
    return a;
}

static int n_out_channels(AudioDeviceID d) {
    AudioObjectPropertyAddress a = addr(kAudioDevicePropertyStreamConfiguration, kAudioObjectPropertyScopeOutput, 0);
    UInt32 size = 0;
    if (AudioObjectGetPropertyDataSize(d, &a, 0, NULL, &size) || size == 0) return 0;
    AudioBufferList *bl = malloc(size);
    int n = 0;
    if (!AudioObjectGetPropertyData(d, &a, 0, NULL, &size, bl))
        for (UInt32 i = 0; i < bl->mNumberBuffers; i++) n += (int)bl->mBuffers[i].mNumberChannels;
    free(bl);
    return n;
}

static void name_of(AudioDeviceID d, char *buf, size_t n) {
    AudioObjectPropertyAddress a = addr(kAudioObjectPropertyName, kAudioObjectPropertyScopeGlobal, 0);
    CFStringRef s = NULL;
    UInt32 size = sizeof s;
    buf[0] = 0;
    if (!AudioObjectGetPropertyData(d, &a, 0, NULL, &size, &s) && s) {
        CFStringGetCString(s, buf, (CFIndex)n, kCFStringEncodingUTF8);
        CFRelease(s);
    }
}

static int get_mute(AudioDeviceID d) {  /* 0/1, or -1 if the device has no mute control */
    AudioObjectPropertyAddress a = addr(kAudioDevicePropertyMute, kAudioObjectPropertyScopeOutput, 0);
    UInt32 v = 0, size = sizeof v;
    if (!AudioObjectHasProperty(d, &a) || AudioObjectGetPropertyData(d, &a, 0, NULL, &size, &v)) return -1;
    return v ? 1 : 0;
}

static int set_mute(AudioDeviceID d, UInt32 v) {
    AudioObjectPropertyAddress a = addr(kAudioDevicePropertyMute, kAudioObjectPropertyScopeOutput, 0);
    Boolean ok = false;
    if (!AudioObjectHasProperty(d, &a) || AudioObjectIsPropertySettable(d, &a, &ok) || !ok) return -1;
    return AudioObjectSetPropertyData(d, &a, 0, NULL, sizeof v, &v) ? -1 : 0;
}

/* Volume: the main element if it has one, else the first channel that does. */
static float get_volume(AudioDeviceID d) {
    int nch = n_out_channels(d);
    for (int el = 0; el <= nch; el++) {
        AudioObjectPropertyAddress a = addr(kAudioDevicePropertyVolumeScalar, kAudioObjectPropertyScopeOutput, (UInt32)el);
        Float32 v;
        UInt32 size = sizeof v;
        if (AudioObjectHasProperty(d, &a) && !AudioObjectGetPropertyData(d, &a, 0, NULL, &size, &v)) return v;
    }
    return -1;
}

static int set_volume(AudioDeviceID d, Float32 v) {
    int nch = n_out_channels(d), done = 0;
    for (int el = 0; el <= nch; el++) {
        AudioObjectPropertyAddress a = addr(kAudioDevicePropertyVolumeScalar, kAudioObjectPropertyScopeOutput, (UInt32)el);
        Boolean ok = false;
        if (AudioObjectHasProperty(d, &a) && !AudioObjectIsPropertySettable(d, &a, &ok) && ok &&
            !AudioObjectSetPropertyData(d, &a, 0, NULL, sizeof v, &v))
            done++;
    }
    return done ? 0 : -1;
}

static int devices(AudioDeviceID **out) {
    AudioObjectPropertyAddress a = addr(kAudioHardwarePropertyDevices, kAudioObjectPropertyScopeGlobal, 0);
    UInt32 size = 0;
    if (AudioObjectGetPropertyDataSize(kAudioObjectSystemObject, &a, 0, NULL, &size)) return 0;
    *out = malloc(size);
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &a, 0, NULL, &size, *out)) return 0;
    return (int)(size / sizeof(AudioDeviceID));
}

int main(int argc, char **argv) {
    AudioDeviceID *ds = NULL;
    int n = devices(&ds);
    char name[256];
    if (argc == 2 && !strcmp(argv[1], "list")) {
        for (int i = 0; i < n; i++) {
            if (n_out_channels(ds[i]) == 0) continue;
            name_of(ds[i], name, sizeof name);
            int m = get_mute(ds[i]);
            float v = get_volume(ds[i]);
            printf("%s\t%s\t", name, m < 0 ? "-" : (m ? "1" : "0"));
            if (v < 0) printf("-\n"); else printf("%.2f\n", v);
        }
        return 0;
    }
    if (argc < 3) {
        fputs("usage: audioctl list | mute NAME | unmute NAME | volume NAME 0-1\n", stderr);
        return 64;
    }
    for (int i = 0; i < n; i++) {
        if (n_out_channels(ds[i]) == 0) continue;
        name_of(ds[i], name, sizeof name);
        if (strcmp(name, argv[2])) continue;
        if (!strcmp(argv[1], "mute")) {
            if (set_mute(ds[i], 1) == 0) return 0;
            return set_volume(ds[i], 0) ? 1 : 0;
        }
        if (!strcmp(argv[1], "unmute")) return set_mute(ds[i], 0) ? 1 : 0;
        if (!strcmp(argv[1], "volume") && argc == 4) return set_volume(ds[i], (Float32)atof(argv[3])) ? 1 : 0;
        fputs("usage: audioctl list | mute NAME | unmute NAME | volume NAME 0-1\n", stderr);
        return 64;
    }
    fprintf(stderr, "audioctl: no output device named %s\n", argv[2]);
    return 2;
}
