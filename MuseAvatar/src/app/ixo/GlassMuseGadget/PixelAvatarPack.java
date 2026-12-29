package app.ixo.GlassMuseGadget;

import android.graphics.Bitmap;
import android.graphics.Color;

import java.io.File;
import java.io.FileInputStream;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.HashMap;
import java.util.Map;

/**
 * Pure-Java parser for Meta Muse official MSPIX01 (static) and MSPIX02 (animated)
 * pixel avatar packs per protocols/PIXEL_AVATAR.md.
 */
public class PixelAvatarPack {
    public static final int ACTION_IDLE = 0;
    public static final int ACTION_LISTENING = 1;
    public static final int ACTION_THINKING = 2;
    public static final int ACTION_WORKING = 3;
    public static final int ACTION_SPEAKING = 4;
    public static final int ACTION_HAPPY = 5;
    public static final int ACTION_TAP = 6;
    public static final int ACTION_BOOT = 7;
    public static final int ACTION_ERROR = 8;
    public static final int ACTION_OFF = 9;

    public static class Frame {
        public Bitmap bitmap;
        public int durationMs;
    }

    public static class Action {
        public boolean loop;
        public Frame[] frames;
        public int totalMs;
    }

    public int width;
    public int height;
    public boolean isV2;
    private final Map<Integer, Action> actions = new HashMap<Integer, Action>();

    public Bitmap getFrame(int actionId, long nowMs) {
        Action a = actions.get(actionId);
        if (a == null && actionId == ACTION_TAP) a = actions.get(ACTION_HAPPY);
        if (a == null && actionId == ACTION_HAPPY) a = actions.get(ACTION_TAP);
        if (a == null && actionId == ACTION_THINKING) a = actions.get(ACTION_WORKING);
        if (a == null && actionId == ACTION_WORKING) a = actions.get(ACTION_THINKING);
        if (a == null) a = actions.get(ACTION_IDLE);
        if (a == null || a.frames == null || a.frames.length == 0) return null;
        if (a.frames.length == 1 || a.totalMs <= 0) return a.frames[0].bitmap;
        long t = a.loop ? (nowMs % a.totalMs) : Math.min(nowMs, a.totalMs - 1);
        long acc = 0;
        for (Frame f : a.frames) {
            acc += f.durationMs;
            if (t < acc) return f.bitmap;
        }
        return a.frames[a.frames.length - 1].bitmap;
    }

    private static Bitmap decodeFrameBitmap(ByteBuffer bb, int w, int h, int paletteCount) {
        int[] palette = new int[paletteCount];
        for (int i = 0; i < paletteCount; i++) {
            int rgb565 = bb.getShort() & 0xffff;
            int r = ((rgb565 >> 11) & 0x1f) * 255 / 31;
            int g = ((rgb565 >> 5) & 0x3f) * 255 / 63;
            int b = (rgb565 & 0x1f) * 255 / 31;
            palette[i] = Color.rgb(r, g, b);
        }
        byte[] indices = new byte[w * h];
        byte[] alphas = new byte[w * h];
        bb.get(indices);
        bb.get(alphas);
        int[] pixels = new int[w * h];
        for (int i = 0; i < w * h; i++) {
            int idx = indices[i] & 0xff;
            int alpha = alphas[i] & 0xff;
            int base = (idx < paletteCount) ? palette[idx] : 0;
            pixels[i] = Color.argb(alpha, Color.red(base), Color.green(base), Color.blue(base));
        }
        return Bitmap.createBitmap(pixels, w, h, Bitmap.Config.ARGB_8888);
    }

    public static PixelAvatarPack loadFromFile(File f) {
        if (f == null || !f.exists() || f.length() < 64 || f.length() > 65536) return null;
        FileInputStream fis = null;
        try {
            byte[] data = new byte[(int) f.length()];
            fis = new FileInputStream(f);
            int off = 0;
            while (off < data.length) {
                int r = fis.read(data, off, data.length - off);
                if (r <= 0) break;
                off += r;
            }
            if (off < 64) return null;

            ByteBuffer bb = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
            byte[] magic = new byte[8];
            bb.get(magic);
            String m = new String(magic, "US-ASCII");
            boolean v1 = m.startsWith("MSPIX01");
            boolean v2 = m.startsWith("MSPIX02");
            if (!v1 && !v2) return null;

            int totalSize = bb.getInt();
            if (totalSize != data.length) return null;
            int w = bb.getShort() & 0xffff;
            int h = bb.getShort() & 0xffff;
            int count = bb.getShort() & 0xffff;
            int flags = bb.getShort() & 0xffff;
            if (w < 16 || w > 128 || h < 16 || h > 128 || flags != 0) return null;

            /* Skip capabilities (4), source_key (32), payload_crc (4), header_crc (4) */
            bb.position(64);

            PixelAvatarPack pack = new PixelAvatarPack();
            pack.width = w;
            pack.height = h;
            pack.isV2 = v2;

            if (v1) {
                if (count < 1 || count > 64) return null;
                Frame fr = new Frame();
                fr.durationMs = 1000;
                fr.bitmap = decodeFrameBitmap(bb, w, h, count);
                Action a = new Action();
                a.loop = true;
                a.totalMs = 1000;
                a.frames = new Frame[] { fr };
                pack.actions.put(ACTION_IDLE, a);
                return pack;
            }

            /* MSPIX02: animated actions */
            for (int i = 0; i < count; i++) {
                if (bb.remaining() < 8) return null;
                int actionId = bb.getShort() & 0xffff;
                int aFlags = bb.getShort() & 0xffff;
                int frameCount = bb.getShort() & 0xffff;
                bb.getShort(); /* reserved */
                if (frameCount < 1 || frameCount > 30) return null;

                Action a = new Action();
                a.loop = (aFlags & 1) != 0;
                a.frames = new Frame[frameCount];
                int sumMs = 0;
                for (int fi = 0; fi < frameCount; fi++) {
                    if (bb.remaining() < 12) return null;
                    int dur = bb.getShort() & 0xffff;
                    int palCount = bb.getShort() & 0xffff;
                    int payloadSz = bb.getInt();
                    bb.getInt(); /* frame_crc */
                    if (palCount < 1 || palCount > 64 || bb.remaining() < payloadSz) return null;
                    Frame fr = new Frame();
                    fr.durationMs = dur;
                    fr.bitmap = decodeFrameBitmap(bb, w, h, palCount);
                    a.frames[fi] = fr;
                    sumMs += dur;
                }
                a.totalMs = sumMs;
                pack.actions.put(actionId, a);
            }
            return pack.actions.containsKey(ACTION_IDLE) ? pack : null;
        } catch (Exception ignored) {
            return null;
        } finally {
            if (fis != null) {
                try { fis.close(); } catch (Exception ignored) {}
            }
        }
    }
}
