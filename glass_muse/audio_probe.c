#include <errno.h>
#include <fcntl.h>
#include <sound/asound.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

static void mask_set(struct snd_mask *m, unsigned int bit) {
    m->bits[bit / 32] |= (1u << (bit % 32));
}

static void interval_set(struct snd_interval *i, unsigned int min, unsigned int max) {
    memset(i, 0, sizeof(*i));
    i->min = min;
    i->max = max;
    i->integer = 1;
}

static int try_open(const char *dev, int rate, int ch) {
    int fd = open(dev, O_RDWR | O_NONBLOCK);
    if (fd < 0) return -errno;
    struct snd_pcm_hw_params p;
    memset(&p, 0, sizeof(p));
    for (int k = 0; k < SNDRV_PCM_HW_PARAM_LAST_MASK + 1; k++) memset(&p.masks[k], 0xff, sizeof(p.masks[k]));
    for (int k = 0; k < SNDRV_PCM_HW_PARAM_LAST_INTERVAL - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL + 1; k++) {
        p.intervals[k].min = 0;
        p.intervals[k].max = ~0u;
    }
    p.rmask = ~0u;
    memset(&p.masks[SNDRV_PCM_HW_PARAM_ACCESS], 0, sizeof(struct snd_mask));
    mask_set(&p.masks[SNDRV_PCM_HW_PARAM_ACCESS], SNDRV_PCM_ACCESS_RW_INTERLEAVED);
    memset(&p.masks[SNDRV_PCM_HW_PARAM_FORMAT], 0, sizeof(struct snd_mask));
    mask_set(&p.masks[SNDRV_PCM_HW_PARAM_FORMAT], SNDRV_PCM_FORMAT_S16_LE);
    interval_set(&p.intervals[SNDRV_PCM_HW_PARAM_CHANNELS - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL], ch, ch);
    interval_set(&p.intervals[SNDRV_PCM_HW_PARAM_RATE - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL], rate, rate);
    interval_set(&p.intervals[SNDRV_PCM_HW_PARAM_PERIOD_SIZE - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL], 256, 4096);
    interval_set(&p.intervals[SNDRV_PCM_HW_PARAM_PERIODS - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL], 2, 16);

    int rc = ioctl(fd, SNDRV_PCM_IOCTL_HW_PARAMS, &p);
    int err = errno;
    close(fd);
    return (rc == 0) ? 0 : -err;
}

int main(void) {
    const char *devs[] = {
        "/dev/snd/pcmC0D0c", "/dev/snd/pcmC0D1c", "/dev/snd/pcmC0D2c",
        "/dev/snd/pcmC0D8c", "/dev/snd/pcmC0D10c", "/dev/snd/pcmC0D11c",
        "/dev/snd/pcmC0D0p", "/dev/snd/pcmC0D2p", "/dev/snd/pcmC0D3p",
        "/dev/snd/pcmC0D6p", "/dev/snd/pcmC0D8p", "/dev/snd/pcmC0D9p",
    };
    int rates[] = { 48000, 44100, 16000, 8000 };
    for (size_t i = 0; i < sizeof(devs) / sizeof(devs[0]); i++) {
        int found = 0;
        for (size_t r = 0; r < sizeof(rates) / sizeof(rates[0]); r++) {
            for (int ch = 1; ch <= 2; ch++) {
                int rc = try_open(devs[i], rates[r], ch);
                if (rc == 0) {
                    printf("[OK] %s  rate=%d  ch=%d\n", devs[i], rates[r], ch);
                    found = 1;
                }
            }
        }
        if (!found) {
            int rc = try_open(devs[i], 48000, 2);
            printf("[--] %s  (sample err: %s)\n", devs[i], strerror(-rc));
        }
    }
    return 0;
}
