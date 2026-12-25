package com.bi0medengr.launchpad;

import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.HttpURLConnection;
import java.net.InetAddress;
import java.net.InterfaceAddress;
import java.net.NetworkInterface;
import java.net.SocketTimeoutException;
import java.net.URL;
import java.security.MessageDigest;
import java.security.SecureRandom;
import java.util.Collections;
import javax.crypto.Mac;
import javax.crypto.spec.SecretKeySpec;

/** Finds the Mac: the last address, then a broadcast, then USB (adb reverse). The Mac has to
 *  prove it holds the pad's key before the key is ever sent to it. */
final class Finder {
    static final int PORT = 8765;
    private final String pad, key;

    Finder(String pad, String key) { this.pad = pad; this.key = key; }

    /** "host:port", or null. */
    String find(String last) {
        String r = last == null ? null : hello(last);
        if (r == null) r = broadcast();
        if (r == null) r = hello("127.0.0.1:" + PORT);
        return r;
    }

    private static String hex(byte[] b) {
        StringBuilder s = new StringBuilder();
        for (byte x : b) s.append(String.format("%02x", x & 0xff));
        return s.toString();
    }

    private static String nonce() {
        byte[] b = new byte[16];
        new SecureRandom().nextBytes(b);
        return hex(b);
    }

    /** The port in a genuine reply, else -1. */
    private int check(String reply, String nonce) {
        try {
            String[] p = reply.trim().split(" ");
            if (p.length != 3 || !p[0].equals("elgringo!")) return -1;
            Mac m = Mac.getInstance("HmacSHA256");
            m.init(new SecretKeySpec(key.getBytes("UTF-8"), "HmacSHA256"));
            String want = hex(m.doFinal(("here " + pad + " " + nonce + " " + p[1]).getBytes("UTF-8")));
            return MessageDigest.isEqual(want.getBytes("UTF-8"), p[2].getBytes("UTF-8")) ? Integer.parseInt(p[1]) : -1;
        } catch (Exception e) {
            return -1;
        }
    }

    private String hello(String hostPort) {
        HttpURLConnection c = null;
        try {
            String n = nonce();
            c = (HttpURLConnection) new URL("http://" + hostPort + "/pad/hello?pad=" + pad + "&nonce=" + n).openConnection();
            c.setConnectTimeout(1500);
            c.setReadTimeout(2500);
            c.setInstanceFollowRedirects(false);
            if (c.getResponseCode() != 200) return null;
            String line = new BufferedReader(new InputStreamReader(c.getInputStream(), "UTF-8")).readLine();
            return line != null && check(line, n) > 0 ? hostPort : null;
        } catch (Exception e) {
            return null;
        } finally {
            if (c != null) c.disconnect();
        }
    }

    private String broadcast() {
        try (DatagramSocket s = new DatagramSocket()) {
            String n = nonce();
            byte[] q = ("elgringo? " + pad + " " + n).getBytes("UTF-8");
            s.setBroadcast(true);
            for (NetworkInterface i : Collections.list(NetworkInterface.getNetworkInterfaces())) {
                if (!i.isUp() || i.isLoopback()) continue;
                for (InterfaceAddress a : i.getInterfaceAddresses()) {
                    InetAddress b = a.getBroadcast();
                    if (b != null) s.send(new DatagramPacket(q, q.length, b, PORT));
                }
            }
            long end = System.currentTimeMillis() + 2000;
            for (long left; (left = end - System.currentTimeMillis()) > 0; ) {
                s.setSoTimeout((int) left);
                DatagramPacket p = new DatagramPacket(new byte[200], 200);
                s.receive(p);
                int port = check(new String(p.getData(), 0, p.getLength(), "UTF-8"), n);
                if (port > 0) return p.getAddress().getHostAddress() + ":" + port;
            }
        } catch (SocketTimeoutException e) {
            return null;
        } catch (Exception e) {
            return null;
        }
        return null;
    }
}
