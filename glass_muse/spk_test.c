#include <fcntl.h>
#include <math.h>
#include <sound/asound.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static void mask_set(struct snd_mask *m, unsigned int bit) { m->bits[bit / 32] |= (1u << (bit % 32)); }
static void interval_set(struct snd_interval *i, unsigned int min, unsigned int max) {
    memset(i, 0, sizeof(*i)); i->min = min; i->max = max; i->integer = 1;
}

static void beep(const char *dev, int rate, int ch, int freq, int ms) {
    int fd = open(dev, O_RDWR);
    if (fd < 0) { printf("[-] %s open fail\n", dev); return; }
    struct snd_pcm_hw_params p;
    memset(&p, 0, sizeof(p));
    for (int k = 0; k < SNDRV_PCM_HW_PARAM_LAST_MASK + 1; k++) memset(&p.masks[k], 0xff, sizeof(p.masks[k]));
    for (int k = 0; k < SNDRV_PCM_HW_PARAM_LAST_INTERVAL - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL + 1; k++) {
        p.intervals[k].min = 0; p.intervals[k].max = ~0u;
    }
    p.rmask = ~0u;
    memset(&p.masks[SNDRV_PCM_HW_PARAM_ACCESS], 0, sizeof(struct snd_mask));
    mask_set(&p.masks[SNDRV_PCM_HW_PARAM_ACCESS], SNDRV_PCM_ACCESS_RW_INTERLEAVED);
    memset(&p.masks[SNDRV_PCM_HW_PARAM_FORMAT], 0, sizeof(struct snd_mask));
    mask_set(&p.masks[SNDRV_PCM_HW_PARAM_FORMAT], SNDRV_PCM_FORMAT_S16_LE);
    interval_set(&p.intervals[SNDRV_PCM_HW_PARAM_CHANNELS - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL], ch, ch);
    interval_set(&p.intervals[SNDRV_PCM_HW_PARAM_RATE - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL], rate, rate);
    interval_set(&p.intervals[SNDRV_PCM_HW_PARAM_PERIOD_SIZE - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL], 256, 1024);
    interval_set(&p.intervals[SNDRV_PCM_HW_PARAM_PERIODS - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL], 2, 8);
    if (ioctl(fd, SNDRV_PCM_IOCTL_HW_PARAMS, &p) < 0) {
        printf("[-] %s hw_params fail (%d/%d)\n", dev, rate, ch);
        close(fd);
        return;
    }
    struct snd_pcm_sw_params sw;
    memset(&sw, 0, sizeof(sw));
    sw.period_step = 1; sw.avail_min = 128; sw.start_threshold = 128; sw.stop_threshold = 65536;
    ioctl(fd, SNDRV_PCM_IOCTL_SW_PARAMS, &sw);
    ioctl(fd, SNDRV_PCM_IOCTL_PREPARE);

    printf("[*] Playing %d Hz on %s (%d Hz, %d ch)...\n", freq, dev, rate, ch);
    int total = (rate * ms) / 1000;
    int16_t buf[1024];
    int pos = 0;
    while (pos < total) {
        int n = (total - pos > 256) ? 256 : (total - pos);
        for (int i = 0; i < n; i++) {
            int16_t s = (int16_t)(sinf(6.2831853f * freq * (pos + i) / rate) * 14000.0f);
            if (ch == 2) { buf[i*2] = s; buf[i*2+1] = s; } else { buf[i] = s; }
        }
        struct snd_xferi x; memset(&x, 0, sizeof(x)); x.buf = buf; x.frames = n;
        ioctl(fd, SNDRV_PCM_IOCTL_WRITEI_FRAMES, &x);
        pos += n;
    }
    ioctl(fd, SNDRV_PCM_IOCTL_DRAIN);
    close(fd);
}

int main(void) {
    beep("/dev/snd/pcmC0D2p", 16000, 1, 440, 600);
    sleep(1);
    beep("/dev/snd/pcmC0D0p", 48000, 2, 660, 600);
    sleep(1);
    beep("/dev/snd/pcmC0D3p", 48000, 2, 880, 600);
    return 0;
}
