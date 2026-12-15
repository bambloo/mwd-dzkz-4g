package com.mwd.android.dzkz;

import android.app.Fragment;
import android.os.Bundle;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.widget.EditText;

import com.mwd.android.dzkz.databinding.ActivityLoginBinding;

import org.json.JSONObject;

import java.net.URI;

public class LoginFragment extends Fragment {
    private static final String DEFAULT_SERVER = "tls://47.107.28.40:19981";
    private ActivityLoginBinding binding;

    @Override public View onCreateView(LayoutInflater inflater, ViewGroup container, Bundle state) {
        binding = ActivityLoginBinding.inflate(inflater, container, false);
        String savedServer = getActivity().getSharedPreferences("settings", 0).getString("server_address", DEFAULT_SERVER);
        if (savedServer.startsWith("tcp://")) savedServer = "tls://" + savedServer.substring(6);
        binding.server.setText(savedServer);
        Bundle inputs = getArguments();
        if (inputs != null) {
            String inputServer = inputs.getString("server", savedServer);
            binding.server.setText(inputServer.startsWith("tcp://") ? "tls://" + inputServer.substring(6) : inputServer);
            binding.serverSettings.setVisibility(inputs.getBoolean("server_settings_open") ? View.VISIBLE : View.GONE);
            binding.username.setText(inputs.getString("username", ""));
            binding.password.setText(inputs.getString("password", ""));
        }
        binding.serverSettingsToggle.setOnClickListener(clicked -> binding.serverSettings.setVisibility(
            binding.serverSettings.getVisibility() == View.VISIBLE ? View.GONE : View.VISIBLE));
        binding.resetServer.setOnClickListener(clicked -> {
            binding.server.setText(DEFAULT_SERVER);
            getActivity().getSharedPreferences("settings", 0).edit().putString("server_address", DEFAULT_SERVER).apply();
        });
        ((MainActivity) getActivity()).setupLanguageSelector(binding.languageSelector);
        binding.login.setOnClickListener(clicked -> authenticate(binding.server, binding.username, binding.password, false));
        binding.register.setOnClickListener(clicked -> authenticate(binding.server, binding.username, binding.password, true));
        return binding.getRoot();
    }

    Bundle getInputs() {
        Bundle inputs = new Bundle();
        if (binding != null) {
            inputs.putString("server", binding.server.getText().toString());
            inputs.putBoolean("server_settings_open", binding.serverSettings.getVisibility() == View.VISIBLE);
            inputs.putString("username", binding.username.getText().toString());
            inputs.putString("password", binding.password.getText().toString());
        }
        return inputs;
    }

    @Override public void onDestroyView() {
        binding = null;
        super.onDestroyView();
    }

    private void authenticate(EditText server, EditText username, EditText password, boolean register) {
        MainActivity activity = (MainActivity) getActivity();
        if (activity == null) return;
        String usernameValue = username.getText().toString().trim();
        String passwordValue = password.getText().toString();
        boolean valid = true;
        if (!usernameValue.matches("[a-zA-Z0-9_]{3,32}")) {
            username.setError(getString(R.string.username_format_error));
            valid = false;
        } else {
            username.setError(null);
        }
        if (passwordValue.length() < 8 || passwordValue.length() > 128) {
            password.setError(getString(R.string.password_format_error));
            valid = false;
        } else {
            password.setError(null);
        }
        if (!valid) return;
        String address = server.getText().toString().trim();
        try {
            URI uri = URI.create(address);
            if (uri.getHost() == null || !"tls".equals(uri.getScheme()) || uri.getPort() < 1 || uri.getPort() > 65535 || uri.getUserInfo() != null || uri.getQuery() != null || uri.getFragment() != null || (uri.getPath() != null && !uri.getPath().isEmpty() && !uri.getPath().equals("/"))) {
                activity.message(getString(R.string.invalid_server_port));
                return;
            }
            activity.getSharedPreferences("settings", 0).edit().putString("server_address", address).apply();
            JSONObject body = new JSONObject().put("username", usernameValue).put("password", passwordValue);
            Api candidate = new Api(address);
            activity.execute(() -> {
                if (register) candidate.request("register", body);
                return candidate.request("login", body);
            }, result -> {
                JSONObject login = new JSONObject(result);
                candidate.token = login.getString("token");
                candidate.isAdmin = login.optBoolean("isAdmin", false);
                if (!isAdded() || getActivity() != activity) {
                    candidate.stopListening();
                    return;
                }
                activity.onLogin(candidate);
            });
        } catch (Exception error) {
            activity.message(getString(R.string.invalid_server));
        }
    }
}