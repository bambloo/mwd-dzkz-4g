package com.mwd.android.dzkz;

import android.app.Activity;
import android.app.AlertDialog;
import android.app.Fragment;
import android.content.Context;
import android.content.res.Configuration;
import android.content.res.Resources;
import android.os.Bundle;
import android.view.View;
import android.widget.AdapterView;
import android.widget.Spinner;
import android.widget.Toast;

import com.mwd.android.dzkz.databinding.ActivityMainBinding;

import org.json.JSONObject;

import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;
import java.util.Locale;

public class MainActivity extends Activity {
    private final ExecutorService worker = Executors.newFixedThreadPool(3);
    private Api api;
    private static final String[] LANGUAGES = { "", "zh-CN", "en", "vi" };

    interface Work { String run() throws Exception; }
    interface Done { void accept(String result) throws Exception; }

    @Override protected void attachBaseContext(Context base) {
        String language = base.getSharedPreferences("settings", MODE_PRIVATE).getString("language", "");
        Configuration config = new Configuration(base.getResources().getConfiguration());
        if (!language.isEmpty()) config.setLocale(Locale.forLanguageTag(language));
        super.attachBaseContext(base.createConfigurationContext(config));
    }

    void setupLanguageSelector(Spinner selector) {
        selector.setSelection(languageIndex());
        selector.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override public void onItemSelected(AdapterView<?> parent, View view, int position, long id) {
                setLanguage(position);
            }
            @Override public void onNothingSelected(AdapterView<?> parent) {}
        });
    }

    private int languageIndex() {
        String selected = getSharedPreferences("settings", MODE_PRIVATE).getString("language", "");
        for (int position = 0; position < LANGUAGES.length; position++) {
            if (LANGUAGES[position].equals(selected)) return position;
        }
        return 0;
    }

    void showLanguageDialog() {
        new AlertDialog.Builder(this).setTitle(R.string.language)
            .setSingleChoiceItems(R.array.language_options, languageIndex(), (dialog, position) -> {
                dialog.dismiss();
                setLanguage(position);
            })
            .setNegativeButton(R.string.cancel, null).show();
    }

    private void setLanguage(int position) {
        String language = LANGUAGES[position];
        if (language.equals(getSharedPreferences("settings", MODE_PRIVATE).getString("language", ""))) return;
        getSharedPreferences("settings", MODE_PRIVATE).edit().putString("language", language).apply();
        Configuration config = new Configuration(getResources().getConfiguration());
        config.setLocales(language.isEmpty() ? Resources.getSystem().getConfiguration().getLocales() :
            new android.os.LocaleList(Locale.forLanguageTag(language)));
        getResources().updateConfiguration(config, getResources().getDisplayMetrics());
        Fragment current = getFragmentManager().findFragmentById(R.id.fragment_container);
        Fragment replacement;
        if (current instanceof LoginFragment) {
            replacement = new LoginFragment();
            replacement.setArguments(((LoginFragment) current).getInputs());
        } else if (current instanceof HomeFragment) {
            replacement = new HomeFragment();
            replacement.setArguments(((HomeFragment) current).getUiState());
        } else return;
        getFragmentManager().beginTransaction().replace(R.id.fragment_container, replacement).commit();
    }
    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        ActivityMainBinding binding = ActivityMainBinding.inflate(getLayoutInflater());
        binding.getRoot().setOnApplyWindowInsetsListener((view, insets) -> {
            view.setPadding(insets.getSystemWindowInsetLeft(), insets.getSystemWindowInsetTop(),
                insets.getSystemWindowInsetRight(), insets.getSystemWindowInsetBottom());
            return insets;
        });
        setContentView(binding.getRoot());
        showLogin();
    }

    @Override protected void onDestroy() {
        if (api != null) api.stopListening();
        worker.shutdownNow();
        super.onDestroy();
    }

    void execute(Work work, Done done) {
        Api current = api;
        worker.execute(() -> {
            try {
                String result = work.run();
                runOnUiThread(() -> {
                    try { done.accept(result); } catch (Exception error) { message(error.getMessage()); }
                });
            } catch (Exception error) {
                runOnUiThread(() -> {
                    if (current != null && api == current && error instanceof Api.ApiException &&
                        "AUTH_REQUIRED".equals(((Api.ApiException) error).code)) {
                        sessionExpired();
                    } else {
                        message(localizeError(error));
                    }
                });
            }
        });
    }

    private String localizeError(Exception error) {
        if (error instanceof javax.net.ssl.SSLException) return getString(R.string.tls_error);
        String text = error.getMessage();
        if (text == null) return getString(R.string.network_error);
        switch (text) {
            case Api.CONNECTION_LOST: return getString(R.string.connection_lost);
            case Api.REQUEST_TIMEOUT: return getString(R.string.request_timeout);
            case "Invalid credentials": return getString(R.string.invalid_credentials);
            case "Invalid password": return getString(R.string.password_format_error);
            case "Incorrect current password": return getString(R.string.incorrect_current_password);
            case "Username already exists": return getString(R.string.username_exists);
            case "Login required": return getString(R.string.login_required);
            case "Invalid device information": return getString(R.string.invalid_device);
            case "Invalid binding code": return getString(R.string.invalid_binding_code);
            case "Too many binding attempts": return getString(R.string.binding_rate_limited);
            case "Administrator cannot bind devices": return getString(R.string.admin_cannot_bind);
            case "Device already bound": return getString(R.string.device_bound);
            case "Invalid device ID": return getString(R.string.invalid_device_id);
            case "Device not found": return getString(R.string.device_not_found);
            case "Device is offline": return getString(R.string.device_offline);
            case "Already subscribed": return getString(R.string.already_subscribed);
            case "Invalid action": return getString(R.string.invalid_command);
            case "Minutes must be between 0 and 999": return getString(R.string.invalid_minutes);
            default: return getString(R.string.network_error);
        }
    }

    void message(String value) { Toast.makeText(this, value, Toast.LENGTH_LONG).show(); }

    Api getApi() { return api; }

    private void showLogin() {
        getFragmentManager().beginTransaction().replace(R.id.fragment_container, new LoginFragment()).commit();
    }

    void onLogin(Api candidate) {
        if (api != null) api.stopListening();
        api = candidate;
        getFragmentManager().beginTransaction().replace(R.id.fragment_container, new HomeFragment()).commit();
    }

    void showUserInfo() {
        getFragmentManager().beginTransaction().replace(R.id.fragment_container, new UserInfoFragment()).commit();
    }

    void showHome() {
        getFragmentManager().beginTransaction().replace(R.id.fragment_container, new HomeFragment()).commit();
    }

    @Override public void onBackPressed() {
        if (getFragmentManager().findFragmentById(R.id.fragment_container) instanceof UserInfoFragment) {
            showHome();
        } else {
            super.onBackPressed();
        }
    }

    void sessionExpired() {
        if (api != null) api.stopListening();
        api = null;
        showLogin();
        message(getString(R.string.session_expired));
    }

    void logout() {
        Api current = api;
        if (current == null) return;
        current.stopListening();
        api = null;
        showLogin();
        worker.execute(() -> {
            try { current.request("logout", new JSONObject()); }
            catch (Exception ignored) {}
            finally { current.stopListening(); }
        });
    }
}