#include <fcntl.h>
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

int main(int argc, char **argv) {
    const char *dev = (argc > 1) ? argv[1] : "/dev/snd/pcmC0D2c";
    const char *out = (argc > 2) ? argv[2] : "/data/local/tmp/mic_test.pcm";
    int fd = open(dev, O_RDWR);
    if (fd < 0) { perror("open"); return 1; }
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
    interval_set(&p.intervals[SNDRV_PCM_HW_PARAM_CHANNELS - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL], 1, 1);
    interval_set(&p.intervals[SNDRV_PCM_HW_PARAM_RATE - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL], 16000, 16000);
    interval_set(&p.intervals[SNDRV_PCM_HW_PARAM_PERIOD_SIZE - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL], 256, 1024);
    interval_set(&p.intervals[SNDRV_PCM_HW_PARAM_PERIODS - SNDRV_PCM_HW_PARAM_FIRST_INTERVAL], 2, 8);
    if (ioctl(fd, SNDRV_PCM_IOCTL_HW_PARAMS, &p) < 0) { perror("hw_params"); return 1; }
    ioctl(fd, SNDRV_PCM_IOCTL_PREPARE);
    ioctl(fd, SNDRV_PCM_IOCTL_START);

    int ofd = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    int16_t buf[512];
    int total = 0, peak = 0;
    while (total < 32000) { /* 2 seconds @ 16kHz */
        struct snd_xferi x; memset(&x, 0, sizeof(x)); x.buf = buf; x.frames = 512;
        if (ioctl(fd, SNDRV_PCM_IOCTL_READI_FRAMES, &x) < 0) break;
        int n = (int)x.result;
        for (int i = 0; i < n; i++) {
            int a = buf[i] < 0 ? -buf[i] : buf[i];
            if (a > peak) peak = a;
        }
        write(ofd, buf, (size_t)n * 2);
        total += n;
    }
    close(ofd);
    close(fd);
    printf("Recorded %d frames, peak=%d to %s\n", total, peak, out);
    return 0;
}
