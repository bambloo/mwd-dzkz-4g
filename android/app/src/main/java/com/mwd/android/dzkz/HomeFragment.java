package com.mwd.android.dzkz;

import android.app.Fragment;
import android.app.AlertDialog;
import android.graphics.Color;
import android.os.Bundle;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.widget.BaseAdapter;
import android.widget.PopupMenu;

import com.mwd.android.dzkz.databinding.ActivityDevicesBinding;
import com.mwd.android.dzkz.databinding.DialogDeviceBinding;
import com.mwd.android.dzkz.databinding.DialogTimedStartBinding;
import com.mwd.android.dzkz.databinding.ItemDeviceBinding;

import org.json.JSONArray;
import org.json.JSONObject;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Set;

public class HomeFragment extends Fragment {
    private static final String EXPANDED_DEVICES = "expanded_devices";
    private ActivityDevicesBinding binding;
    private final Map<String, JSONObject> devices = new LinkedHashMap<>();
    private final List<String> deviceIds = new ArrayList<>();
    private final Map<String, Integer> devicePositions = new HashMap<>();
    private final Set<String> expandedDevices = new HashSet<>();
    private DeviceAdapter deviceAdapter;
    private Api api;
    private Api.Listener deviceListener;
    private boolean foreground;
    private boolean connected;
    private long refreshVersion;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        Bundle saved = state != null ? state : getArguments();
        if (saved != null) {
            ArrayList<String> expanded = saved.getStringArrayList(EXPANDED_DEVICES);
            if (expanded != null) expandedDevices.addAll(expanded);
        }
    }

    Bundle getUiState() {
        Bundle state = new Bundle();
        state.putStringArrayList(EXPANDED_DEVICES, new ArrayList<>(expandedDevices));
        return state;
    }

    @Override public void onSaveInstanceState(Bundle state) {
        super.onSaveInstanceState(state);
        state.putStringArrayList(EXPANDED_DEVICES, new ArrayList<>(expandedDevices));
    }

    @Override public View onCreateView(LayoutInflater inflater, ViewGroup container, Bundle state) {
        binding = ActivityDevicesBinding.inflate(inflater, container, false);
        MainActivity activity = (MainActivity) getActivity();
        api = activity.getApi();
        binding.addDevice.setVisibility(api != null && api.isAdmin ? View.GONE : View.VISIBLE);
        binding.mainMenu.setOnClickListener(view -> {
            PopupMenu menu = new PopupMenu(activity, view);
            menu.getMenu().add(R.string.user_info).setOnMenuItemClickListener(item -> {
                activity.showUserInfo();
                return true;
            });
            menu.getMenu().add(R.string.language).setOnMenuItemClickListener(item -> {
                activity.showLanguageDialog();
                return true;
            });
            menu.getMenu().add(R.string.logout).setOnMenuItemClickListener(item -> {
                activity.logout();
                return true;
            });
            menu.show();
        });
        binding.addDevice.setOnClickListener(view -> editDevice(null));
        binding.refresh.setOnClickListener(view -> refresh());
        deviceAdapter = new DeviceAdapter();
        binding.deviceList.setAdapter(deviceAdapter);
        updateConnection();
        renderDevices();
        return binding.getRoot();
    }

    @Override public void onStart() {
        super.onStart();
        foreground = true;
        if (deviceAdapter != null) deviceAdapter.notifyDataSetChanged();
        startListener();
        refresh();
    }

    @Override public void onStop() {
        foreground = false;
        MainActivity activity = (MainActivity) getActivity();
        if (activity != null && activity.getApi() == api && api != null && deviceListener != null)
            api.stopListening(deviceListener);
        deviceListener = null;
        connected = false;
        updateConnection();
        super.onStop();
    }

    @Override public void onDestroyView() {
        binding = null;
        deviceAdapter = null;
        super.onDestroyView();
    }

    private boolean active(MainActivity activity, Api current) {
        return binding != null && getActivity() == activity && activity.getApi() == current;
    }

    private void refresh() {
        MainActivity activity = (MainActivity) getActivity();
        Api current = api;
        if (activity == null || current == null) return;
        long version = ++refreshVersion;
        activity.execute(() -> current.request("deviceList", null), result -> {
            if (!active(activity, current) || version != refreshVersion) return;
            JSONArray list = new JSONArray(result);
            devices.clear();
            for (int index = 0; index < list.length(); index++) {
                JSONObject device = list.getJSONObject(index);
                devices.put(device.getString("deviceId"), device);
            }
            expandedDevices.retainAll(devices.keySet());
            renderDevices();
        });
    }

    private void startListener() {
        MainActivity activity = (MainActivity) getActivity();
        Api current = api;
        if (activity == null || current == null) return;
        deviceListener = new Api.Listener() {
            @Override public void onDevice(JSONObject device) {
                activity.runOnUiThread(() -> {
                    if (!active(activity, current) || deviceListener != this) return;
                    String id = device.optString("deviceId");
                    if (devices.containsKey(id)) {
                        devices.put(id, device);
                        if (foreground) updateVisibleDevice(id, device);
                    } else if (current.isAdmin && foreground) {
                        refresh();
                    }
                });
            }
            @Override public void onDeviceListChanged() {
                activity.runOnUiThread(() -> {
                    if (active(activity, current) && deviceListener == this && foreground) refresh();
                });
            }
            @Override public void onConnection(boolean value) {
                activity.runOnUiThread(() -> {
                    if (!active(activity, current) || deviceListener != this) return;
                    connected = value;
                    updateConnection();
                    if (connected && foreground) refresh();
                });
            }
            @Override public void onSessionExpired() {
                activity.runOnUiThread(() -> {
                    if (!active(activity, current) || deviceListener != this) return;
                    activity.sessionExpired();
                });
            }
        };
        current.listen(deviceListener);
    }

    private void updateConnection() {
        if (binding == null) return;
        binding.connectionLabel.setText(connected ? R.string.connected : R.string.reconnecting);
        binding.connectionLabel.setTextColor(connected ? Color.rgb(25, 115, 77) : Color.rgb(170, 80, 30));
    }

    private void renderDevices() {
        if (binding == null || api == null) return;
        deviceIds.clear();
        devicePositions.clear();
        for (String id : devices.keySet()) {
            devicePositions.put(id, deviceIds.size());
            deviceIds.add(id);
        }
        binding.emptyDevices.setVisibility(devices.isEmpty() ? View.VISIBLE : View.GONE);
        deviceAdapter.notifyDataSetChanged();
    }

    private void updateVisibleDevice(String id, JSONObject device) {
        if (binding == null) return;
        Integer position = devicePositions.get(id);
        if (position == null) return;
        View row = binding.deviceList.getChildAt(position - binding.deviceList.getFirstVisiblePosition());
        if (row != null && id.equals(row.getTag(R.id.device_name))) {
            bindDevice((ItemDeviceBinding) row.getTag(), device);
        }
    }

    private final class DeviceAdapter extends BaseAdapter {
        @Override public int getCount() { return deviceIds.size(); }
        @Override public JSONObject getItem(int position) { return devices.get(deviceIds.get(position)); }
        @Override public long getItemId(int position) { return position; }

        @Override public View getView(int position, View recycled, ViewGroup parent) {
            ItemDeviceBinding item;
            if (recycled == null) {
                item = ItemDeviceBinding.inflate(getLayoutInflater(), parent, false);
                recycled = item.getRoot();
                recycled.setTag(item);
            } else {
                item = (ItemDeviceBinding) recycled.getTag();
            }
            bindDevice(item, getItem(position));
            return recycled;
        }
    }

    private void bindDevice(ItemDeviceBinding item, JSONObject device) {
            String id = device.optString("deviceId");
            item.getRoot().setTag(R.id.device_name, id);
            boolean online = device.optBoolean("online");
            JSONObject status = device.optJSONObject("status");
            String name = device.optString("name");
            item.deviceName.setText(name.isEmpty() ? getString(R.string.unbound_device) : name);
            String pairingCode = device.optString("pairingCode", "");
            item.pairingCode.setVisibility(pairingCode.isEmpty() ? View.GONE : View.VISIBLE);
            if (!pairingCode.isEmpty()) item.pairingCode.setText(getString(R.string.pairing_code, pairingCode));
            item.deviceOnline.setText(online ? R.string.online : R.string.offline);
            item.deviceOnline.setTextColor(getResources().getColor(online ? R.color.accent : R.color.warning, null));
            Object errorValue = status == null ? null : status.opt("error");
            item.deviceError.setVisibility(errorValue instanceof Number ? View.VISIBLE : View.GONE);
            if (errorValue instanceof Number) {
                int error = ((Number) errorValue).intValue();
                switch (error) {
                    case 0: item.deviceError.setText(R.string.error_normal); break;
                    case 1: item.deviceError.setText(R.string.current); break;
                    case 5: item.deviceError.setText(R.string.error_overvoltage); break;
                    case 6: item.deviceError.setText(R.string.error_undervoltage); break;
                    default: item.deviceError.setText(getString(R.string.error_unknown, error)); break;
                }
                item.deviceError.setTextColor(getResources().getColor(error == 0 ? R.color.success : R.color.error, null));
            }
            item.deviceIdentity.setText(id + (device.optString("location").isEmpty() ? "" : "  |  " + device.optString("location")));
            String unavailable = getString(R.string.metric_unavailable);
            item.voltageValue.setText(status == null ? unavailable :
                getString(R.string.voltage_value, status.optInt("voltage")));
            item.currentValue.setText(status == null ? unavailable :
                getString(R.string.current_value, status.optInt("current")));
            int remainingSeconds = status == null ? 0 : status.optInt("remainingSeconds");
            item.countdownValue.setText(status == null ? unavailable :
                status.optBoolean("running") && remainingSeconds > 0 ?
                    getString(R.string.countdown_value, remainingSeconds / 60, remainingSeconds % 60) :
                    getString(R.string.countdown_inactive));
            item.waitingStatus.setVisibility(status == null ? View.VISIBLE : View.GONE);
            item.deviceStatus.setVisibility(status == null ? View.GONE : View.VISIBLE);
            if (status != null) {
                item.deviceStatus.setText(status.optBoolean("running") ? R.string.running : R.string.stopped);
            }
            boolean expanded = expandedDevices.contains(id);
            item.deviceDetails.setVisibility(expanded ? View.VISIBLE : View.GONE);
            String detailsAction = getString(expanded ? R.string.hide_device_details : R.string.show_device_details);
            item.deviceDetailsToggle.setContentDescription(detailsAction);
            item.deviceDetailsToggle.setTooltipText(detailsAction);
            item.deviceDetailsToggle.setRotation(expanded ? 180f : 0f);
            item.deviceDetailsToggle.setOnClickListener(view -> {
                if (!expandedDevices.remove(id)) expandedDevices.add(id);
                bindDevice(item, device);
            });
            item.start.setOnClickListener(view -> control(id, "start", 0));
            item.timed.setOnClickListener(view -> timedStart(id));
            item.stop.setOnClickListener(view -> control(id, "stop", 0));
            item.start.setEnabled(online); item.timed.setEnabled(online); item.stop.setEnabled(online);
            item.start.setAlpha(online ? 1f : 0.4f);
            item.timed.setAlpha(online ? 1f : 0.4f);
            item.stop.setAlpha(online ? 1f : 0.4f);
            int manageVisibility = device.optBoolean("canManage", true) ? View.VISIBLE : View.GONE;
            item.edit.setVisibility(manageVisibility);
            item.remove.setVisibility(manageVisibility);
            item.edit.setOnClickListener(view -> editDevice(device));
            item.remove.setOnClickListener(view -> new AlertDialog.Builder(getActivity()).setTitle(R.string.remove_confirm)
                .setMessage(device.optString("name")).setNegativeButton(R.string.cancel, null)
                .setPositiveButton(R.string.remove, (dialog, which) -> removeDevice(id)).show());
    }

    private void editDevice(JSONObject device) {
        MainActivity activity = (MainActivity) getActivity();
        if (activity == null) return;
        boolean adding = device == null;
        DialogDeviceBinding fields = DialogDeviceBinding.inflate(getLayoutInflater());
        if (!adding) {
            fields.deviceId.setText(device.optString("deviceId"));
            fields.deviceNameInput.setText(device.optString("name"));
            fields.deviceLocation.setText(device.optString("location"));
            fields.deviceId.setVisibility(View.GONE);
            fields.deviceCode.setVisibility(View.GONE);
        }
        AlertDialog dialog = new AlertDialog.Builder(activity).setTitle(adding ? R.string.add_device : R.string.edit_device)
            .setView(fields.getRoot()).setNegativeButton(R.string.cancel, null).setPositiveButton(R.string.save, null).create();
        dialog.setOnShowListener(ignored -> dialog.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(view -> {
            String deviceId = fields.deviceId.getText().toString().trim();
            String label = fields.deviceNameInput.getText().toString().trim();
            if (label.isEmpty() || (adding && !deviceId.matches("[0-9]{8}"))) {
                activity.message(getString(R.string.invalid_device_name)); return;
            }
            if (adding && !fields.deviceCode.getText().toString().matches("[0-9]{4}")) {
                fields.deviceCode.setError(getString(R.string.invalid_binding_code));
                return;
            }
            try {
                JSONObject body = new JSONObject().put("deviceId", deviceId).put("name", label).put("location", fields.deviceLocation.getText().toString().trim());
                if (adding) body.put("code", fields.deviceCode.getText().toString());
                Api current = api;
                activity.execute(() -> current.request(adding ? "deviceAdd" : "deviceUpdate", body), result -> {
                    if (!active(activity, current)) return;
                    dialog.dismiss(); refresh();
                });
            } catch (Exception error) { activity.message(getString(R.string.invalid_device)); }
        }));
        dialog.show();
    }

    private void timedStart(String id) {
        MainActivity activity = (MainActivity) getActivity();
        if (activity == null) return;
        DialogTimedStartBinding fields = DialogTimedStartBinding.inflate(getLayoutInflater());
        new AlertDialog.Builder(activity).setTitle(R.string.timed_start).setView(fields.getRoot()).setNegativeButton(R.string.cancel, null)
            .setPositiveButton(R.string.start, (dialog, which) -> {
                try {
                    int value = Integer.parseInt(fields.getRoot().getText().toString());
                    if (value < 1 || value > 999) throw new NumberFormatException();
                    control(id, "start", value);
                } catch (NumberFormatException error) { activity.message(getString(R.string.invalid_minutes)); }
            }).show();
    }

    private void control(String id, String action, int minutes) {
        MainActivity activity = (MainActivity) getActivity();
        if (activity == null) return;
        try {
            JSONObject body = new JSONObject().put("deviceId", id).put("action", action).put("minutes", minutes);
            Api current = api;
            activity.execute(() -> current.request("deviceControl", body), result -> {
                if (active(activity, current)) activity.message(getString(R.string.command_sent));
            });
        } catch (Exception error) { activity.message(getString(R.string.invalid_command)); }
    }

    private void removeDevice(String id) {
        MainActivity activity = (MainActivity) getActivity();
        if (activity == null) return;
        Api current = api;
        activity.execute(() -> current.request("deviceRemove", new JSONObject().put("deviceId", id)), result -> {
            if (active(activity, current)) refresh();
        });
    }
}