#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <termios.h>
#include <unistd.h>

#define HCI_CMD_PKT 0x01
#define HCI_EVT_PKT 0x04

static void hexdump(const char *label, const uint8_t *buf, size_t len) {
    printf("%s (%zu bytes):", label, len);
    for (size_t i = 0; i < len; i++) {
        printf(" %02x", buf[i]);
    }
    printf("\n");
}

static int rfkill_write(const char *path, char val) {
    int fd = open(path, O_WRONLY);
    if (fd < 0) {
        perror("open rfkill");
        return -1;
    }
    ssize_t n = write(fd, &val, 1);
    close(fd);
    return (n == 1) ? 0 : -1;
}

static speed_t baud_to_speed(int baud) {
    switch (baud) {
        case 115200: return B115200;
        case 921600: return B921600;
        case 1500000: return B1500000;
        case 2000000: return B2000000;
        case 3000000: return B3000000;
        case 4000000: return B4000000;
        default: return B115200;
    }
}

static int open_uart(const char *dev, int baud) {
    int fd = open(dev, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0) {
        perror("open uart");
        return -1;
    }
    struct termios tio;
    if (tcgetattr(fd, &tio) < 0) {
        perror("tcgetattr");
        close(fd);
        return -1;
    }
    cfmakeraw(&tio);
    tio.c_cflag |= (CLOCAL | CREAD | CRTSCTS);
    tio.c_cflag &= ~(PARENB | CSTOPB | CSIZE);
    tio.c_cflag |= CS8;
    speed_t spd = baud_to_speed(baud);
    cfsetispeed(&tio, spd);
    cfsetospeed(&tio, spd);
    if (tcsetattr(fd, TCSANOW, &tio) < 0) {
        perror("tcsetattr");
        close(fd);
        return -1;
    }
    tcflush(fd, TCIOFLUSH);
    return fd;
}

static int read_exact(int fd, uint8_t *buf, size_t len, int timeout_ms) {
    size_t got = 0;
    while (got < len) {
        fd_set rfds;
        FD_ZERO(&rfds);
        FD_SET(fd, &rfds);
        struct timeval tv;
        tv.tv_sec = timeout_ms / 1000;
        tv.tv_usec = (timeout_ms % 1000) * 1000;
        int r = select(fd + 1, &rfds, NULL, NULL, &tv);
        if (r <= 0) {
            return -1;
        }
        ssize_t n = read(fd, buf + got, len - got);
        if (n < 0) {
            if (errno == EAGAIN || errno == EINTR) continue;
            return -1;
        }
        if (n == 0) return -1;
        got += (size_t)n;
    }
    return (int)got;
}

static int send_hci_cmd(int fd, uint16_t opcode, const uint8_t *params, uint8_t plen,
                        uint8_t *out_evt, size_t out_cap, int timeout_ms) {
    uint8_t pkt[260];
    pkt[0] = HCI_CMD_PKT;
    pkt[1] = (uint8_t)(opcode & 0xff);
    pkt[2] = (uint8_t)((opcode >> 8) & 0xff);
    pkt[3] = plen;
    if (plen > 0 && params != NULL) {
        memcpy(pkt + 4, params, plen);
    }
    ssize_t total = 4 + plen;
    ssize_t written = 0;
    while (written < total) {
        ssize_t n = write(fd, pkt + written, (size_t)(total - written));
        if (n < 0) {
            if (errno == EAGAIN || errno == EINTR) continue;
            perror("write hci");
            return -1;
        }
        written += n;
    }

    /* Read events until Command Complete (0x0e) for this opcode */
    for (int tries = 0; tries < 8; tries++) {
        uint8_t ptype = 0;
        if (read_exact(fd, &ptype, 1, timeout_ms) < 0) return -1;
        if (ptype != HCI_EVT_PKT) continue;
        uint8_t hdr[2];
        if (read_exact(fd, hdr, 2, timeout_ms) < 0) return -1;
        uint8_t evcode = hdr[0];
        uint8_t elen = hdr[1];
        if (elen > out_cap) return -1;
        if (elen > 0 && read_exact(fd, out_evt, elen, timeout_ms) < 0) return -1;
        if (evcode == 0x0e && elen >= 4) {
            uint16_t rop = (uint16_t)out_evt[1] | ((uint16_t)out_evt[2] << 8);
            if (rop == opcode) {
                return elen;
            }
        }
    }
    return -1;
}

static const char *hci_ver_name(uint8_t v) {
    switch (v) {
        case 4: return "2.1 + EDR";
        case 5: return "3.0 + HS";
        case 6: return "4.0";
        case 7: return "4.1";
        case 8: return "4.2";
        default: return "unknown";
    }
}

int main(int argc, char **argv) {
    const char *dev = "/dev/ttyO1";
    int rfkill_reset = 0;
    int adv_secs = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--rfkill-reset") == 0) {
            rfkill_reset = 1;
        } else if (strcmp(argv[i], "--adv") == 0 && i + 1 < argc) {
            adv_secs = atoi(argv[++i]);
        } else if (argv[i][0] != '-') {
            dev = argv[i];
        }
    }

    if (rfkill_reset) {
        printf("[*] Power-cycling /sys/class/rfkill/rfkill0 ...\n");
        if (rfkill_write("/sys/class/rfkill/rfkill0/state", '0') < 0) return 1;
        usleep(250000);
        if (rfkill_write("/sys/class/rfkill/rfkill0/state", '1') < 0) return 1;
        usleep(500000);
    }

    int bauds[] = {115200, 3000000, 4000000, 921600};
    int fd = -1;
    int active_baud = 0;
    uint8_t evt[260];
    int elen = -1;

    for (size_t i = 0; i < sizeof(bauds) / sizeof(bauds[0]); i++) {
        printf("[*] Probing %s @ %d baud with HCI_Reset...\n", dev, bauds[i]);
        fd = open_uart(dev, bauds[i]);
        if (fd < 0) return 1;
        elen = send_hci_cmd(fd, 0x0c03, NULL, 0, evt, sizeof(evt), 800);
        if (elen >= 4 && evt[3] == 0x00) {
            active_baud = bauds[i];
            printf("[+] HCI_Reset OK @ %d baud!\n", active_baud);
            hexdump("    evt", evt, (size_t)elen);
            break;
        }
        close(fd);
        fd = -1;
    }

    if (fd < 0) {
        fprintf(stderr, "[-] No HCI_Reset response at any tested baud.\n");
        return 2;
    }

    /* 1. Read Local Version Information (0x1001) */
    elen = send_hci_cmd(fd, 0x1001, NULL, 0, evt, sizeof(evt), 1000);
    if (elen >= 12 && evt[3] == 0x00) {
        uint8_t hci_ver = evt[4];
        uint16_t hci_rev = (uint16_t)evt[5] | ((uint16_t)evt[6] << 8);
        uint8_t lmp_ver = evt[7];
        uint16_t mfg = (uint16_t)evt[8] | ((uint16_t)evt[9] << 8);
        uint16_t lmp_sub = (uint16_t)evt[10] | ((uint16_t)evt[11] << 8);
        printf("[+] Local Version:\n");
        printf("    HCI Version : %u (Bluetooth %s), rev=0x%04x\n", hci_ver, hci_ver_name(hci_ver), hci_rev);
        printf("    LMP Version : %u (Bluetooth %s), subver=0x%04x\n", lmp_ver, hci_ver_name(lmp_ver), lmp_sub);
        printf("    Manufacturer: 0x%04x %s\n", mfg, (mfg == 0x000f) ? "(Broadcom)" : "");
    } else {
        fprintf(stderr, "[-] HCI_Read_Local_Version_Information failed (%d)\n", elen);
    }

    /* 2. Read Local Supported Features (0x1003) */
    elen = send_hci_cmd(fd, 0x1003, NULL, 0, evt, sizeof(evt), 1000);
    if (elen >= 12 && evt[3] == 0x00) {
        const uint8_t *f = evt + 4;
        hexdump("[+] LMP Features", f, 8);
        printf("    LE Supported (Controller): %s\n", (f[4] & (1 << 6)) ? "YES" : "NO");
        printf("    BR/EDR Not Supported     : %s\n", (f[4] & (1 << 5)) ? "YES" : "NO");
        printf("    Simultaneous LE + BR/EDR : %s\n", (f[6] & (1 << 1)) ? "YES" : "NO");
    }

    /* 3. LE Read Buffer Size (0x2002) */
    elen = send_hci_cmd(fd, 0x2002, NULL, 0, evt, sizeof(evt), 1000);
    if (elen >= 7 && evt[3] == 0x00) {
        uint16_t le_len = (uint16_t)evt[4] | ((uint16_t)evt[5] << 8);
        uint8_t le_num = evt[6];
        printf("[+] LE Buffer Size: %u bytes x %u packets\n", le_len, le_num);
    } else {
        printf("[-] LE_Read_Buffer_Size failed (%d)\n", elen);
    }

    /* 4. LE Read Local Supported Features (0x2003) */
    elen = send_hci_cmd(fd, 0x2003, NULL, 0, evt, sizeof(evt), 1000);
    if (elen >= 12 && evt[3] == 0x00) {
        hexdump("[+] LE Local Features", evt + 4, 8);
        printf("    LE Encryption: %s\n", (evt[4] & (1 << 0)) ? "YES" : "NO");
    }

    /* 5. LE Read Supported States (0x201c) */
    elen = send_hci_cmd(fd, 0x201c, NULL, 0, evt, sizeof(evt), 1000);
    if (elen >= 12 && evt[3] == 0x00) {
        const uint8_t *s = evt + 4;
        hexdump("[+] LE Supported States", s, 8);
        printf("    Non-connectable Adv      : %s\n", (s[0] & (1 << 0)) ? "YES" : "NO");
        printf("    Scannable Adv            : %s\n", (s[0] & (1 << 1)) ? "YES" : "NO");
        printf("    Connectable Undir. Adv   : %s\n", (s[0] & (1 << 2)) ? "YES" : "NO");
        printf("    Connectable Dir. Adv     : %s\n", (s[0] & (1 << 3)) ? "YES" : "NO");
        printf("    Adv + Slave Role (Periph): %s\n", (s[1] & (1 << 2)) ? "YES" : "NO");
    }

    /* 6. Optional BLE Advertising test */
    if (adv_secs > 0) {
        printf("[*] Starting BLE Peripheral Advertising test (\"GlassBLE\") for %d sec...\n", adv_secs);
        /* Set LE Advertising Parameters (0x2006) */
        uint8_t adv_params[15] = {
            0x00, 0x01, /* interval min: 0x0100 * 0.625ms = 160ms */
            0x00, 0x02, /* interval max: 0x0200 * 0.625ms = 320ms */
            0x00,       /* ADV_IND (connectable undirected advertising) */
            0x00,       /* own addr type: public */
            0x00,       /* peer addr type: public */
            0,0,0,0,0,0,/* peer addr */
            0x07,       /* all 3 adv channels (37, 38, 39) */
            0x00        /* filter policy: allow all */
        };
        elen = send_hci_cmd(fd, 0x2006, adv_params, sizeof(adv_params), evt, sizeof(evt), 1000);
        printf("    LE_Set_Advertising_Parameters status=0x%02x\n", (elen >= 4) ? evt[3] : 0xff);

        /* Set LE Advertising Data (0x2008): Flags + Complete Local Name "GlassBLE" */
        uint8_t adv_data[32];
        memset(adv_data, 0, sizeof(adv_data));
        const char *name = "GlassBLE";
        uint8_t nlen = (uint8_t)strlen(name);
        adv_data[0] = (uint8_t)(3 + 2 + nlen); /* total significant length */
        adv_data[1] = 0x02; /* Flags len */
        adv_data[2] = 0x01; /* Flags type */
        adv_data[3] = 0x06; /* LE General Discoverable | BR/EDR Not Supported */
        adv_data[4] = (uint8_t)(1 + nlen); /* Name len */
        adv_data[5] = 0x09; /* Complete Local Name */
        memcpy(adv_data + 6, name, nlen);
        elen = send_hci_cmd(fd, 0x2008, adv_data, sizeof(adv_data), evt, sizeof(evt), 1000);
        printf("    LE_Set_Advertising_Data status=0x%02x\n", (elen >= 4) ? evt[3] : 0xff);

        /* Enable LE Advertising (0x200a) */
        uint8_t enable = 0x01;
        elen = send_hci_cmd(fd, 0x200a, &enable, 1, evt, sizeof(evt), 1000);
        printf("    LE_Set_Advertise_Enable(1) status=0x%02x\n", (elen >= 4) ? evt[3] : 0xff);

        if (elen >= 4 && evt[3] == 0x00) {
            printf("[+] BCM4330 IS NOW BROADCASTING BLE AS \"GlassBLE\"!\n");
            sleep((unsigned int)adv_secs);
            enable = 0x00;
            send_hci_cmd(fd, 0x200a, &enable, 1, evt, sizeof(evt), 1000);
            printf("[*] Stopped BLE Advertising.\n");
        }
    }

    close(fd);
    return 0;
}
