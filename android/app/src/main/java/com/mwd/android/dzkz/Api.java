package com.mwd.android.dzkz;

import android.util.Log;

import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.BufferedWriter;
import java.io.InputStreamReader;
import java.io.OutputStreamWriter;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.net.URI;
import java.nio.charset.StandardCharsets;
import java.util.HashMap;
import java.util.Map;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.TimeUnit;
import javax.net.ssl.SSLParameters;
import javax.net.ssl.SSLSocket;
import javax.net.ssl.SSLSocketFactory;

final class Api {
    static final String CONNECTION_LOST = "Connection lost";
    static final String REQUEST_TIMEOUT = "Request timed out";

    interface Listener {
        void onDevice(JSONObject device);
        void onDeviceListChanged();
        void onConnection(boolean connected);
        void onSessionExpired();
    }

    private static final class Pending {
        final CountDownLatch done = new CountDownLatch(1);
        JSONObject response;
        Exception error;
    }

    static final class ApiException extends Exception {
        final String code;
        ApiException(String code, String message) { super(message); this.code = code; }
    }

    private final URI address;
    private final Object lock = new Object();
    private final Map<Integer, Pending> pending = new HashMap<>();
    volatile String token;
    boolean isAdmin;
    private Socket socket;
    private BufferedWriter writer;
    private int nextId;
    private volatile Listener listener;
    private volatile Thread listenerThread;

    Api(String address) {
        this.address = URI.create(address);
        if (!"tls".equals(this.address.getScheme())) throw new IllegalArgumentException("TLS required");
    }

    private void connect() throws Exception {
        synchronized (lock) {
            if (socket != null && !socket.isClosed()) return;
            Socket connection = SSLSocketFactory.getDefault().createSocket();
            try {
                connection.connect(new InetSocketAddress(address.getHost(), address.getPort()), 10000);
                connection.setSoTimeout(35000);
                connection.setKeepAlive(true);
                if (connection instanceof SSLSocket) {
                    SSLSocket tls = (SSLSocket) connection;
                    SSLParameters parameters = tls.getSSLParameters();
                    parameters.setEndpointIdentificationAlgorithm("HTTPS");
                    tls.setSSLParameters(parameters);
                    tls.startHandshake();
                }
                BufferedReader reader = new BufferedReader(new InputStreamReader(connection.getInputStream(), StandardCharsets.UTF_8));
                writer = new BufferedWriter(new OutputStreamWriter(connection.getOutputStream(), StandardCharsets.UTF_8));
                socket = connection;
                new Thread(() -> readLoop(connection, reader), "tcp-reader").start();
            } catch (Exception error) {
                Log.w("DeviceTls", "Connection failed: " + error.getClass().getSimpleName() + ": " + error.getMessage());
                try { connection.close(); } catch (Exception ignored) {}
                throw error;
            }
        }
    }

    private void readLoop(Socket connection, BufferedReader reader) {
        try {
            String line;
            while ((line = reader.readLine()) != null) {
                JSONObject message = new JSONObject(line);
                if (message.has("id")) {
                    Pending request;
                    synchronized (lock) { request = pending.remove(message.getInt("id")); }
                    if (request != null) { request.response = message; request.done.countDown(); }
                } else {
                    Listener current = listener;
                    if (current != null && "device".equals(message.optString("event"))) {
                        current.onDevice(message.getJSONObject("device"));
                    } else if (current != null && "deviceListChanged".equals(message.optString("event"))) {
                        current.onDeviceListChanged();
                    } else if (current != null && "sessionExpired".equals(message.optString("event"))) {
                        current.onSessionExpired();
                    }
                }
            }
        } catch (Exception ignored) {
        } finally {
            disconnect(connection);
        }
    }

    private void disconnect(Socket connection) {
        synchronized (lock) {
            if (socket != connection) return;
            socket = null;
            writer = null;
            try { connection.close(); } catch (Exception ignored) {}
            for (Pending request : pending.values()) {
                request.error = new Exception(CONNECTION_LOST);
                request.done.countDown();
            }
            pending.clear();
            lock.notifyAll();
        }
    }

    String request(String command, JSONObject data) throws Exception {
        connect();
        Pending request = new Pending();
        int id;
        synchronized (lock) {
            if (socket == null) throw new Exception(CONNECTION_LOST);
            id = ++nextId;
            JSONObject message = new JSONObject().put("id", id).put("command", command);
            if (token != null) message.put("token", token);
            if (data != null) message.put("data", data);
            pending.put(id, request);
            try {
                writer.write(message.toString());
                writer.newLine();
                writer.flush();
            } catch (Exception error) {
                disconnect(socket);
                throw error;
            }
        }
        if (!request.done.await(15, TimeUnit.SECONDS)) {
            synchronized (lock) { pending.remove(id); }
            throw new Exception(REQUEST_TIMEOUT);
        }
        if (request.error != null) throw request.error;
        if (!request.response.getBoolean("ok")) {
            throw new ApiException(request.response.optString("error"), request.response.optString("message", "Request failed"));
        }
        Object result = request.response.opt("data");
        return result == null ? "null" : result.toString();
    }

    synchronized void listen(Listener callback) {
        if (token == null) return;
        if (listenerThread != null) stopListening();
        listener = callback;
        Thread thread = new Thread(() -> {
            while (Thread.currentThread() == listenerThread) {
                Socket subscribed = null;
                try {
                    connect();
                    synchronized (lock) { subscribed = socket; }
                    request("subscribe", null);
                    if (Thread.currentThread() != listenerThread) break;
                    callback.onConnection(true);
                    synchronized (lock) {
                        while (socket == subscribed && Thread.currentThread() == listenerThread) lock.wait();
                    }
                } catch (ApiException error) {
                    if ("AUTH_REQUIRED".equals(error.code)) {
                        callback.onSessionExpired();
                        break;
                    }
                } catch (Exception ignored) {
                } finally {
                    if (subscribed != null) disconnect(subscribed);
                }
                if (Thread.currentThread() == listenerThread) {
                    callback.onConnection(false);
                    try { Thread.sleep(3000); } catch (InterruptedException ignored) { break; }
                }
            }
        }, "tcp-reconnect");
        listenerThread = thread;
        thread.start();
    }

    synchronized void stopListening(Listener callback) {
        if (listener == callback) stopListening();
    }

    synchronized void stopListening() {
        listener = null;
        Thread thread = listenerThread;
        listenerThread = null;
        if (thread != null) thread.interrupt();
        Socket connection;
        synchronized (lock) { connection = socket; }
        if (connection != null) disconnect(connection);
    }
}