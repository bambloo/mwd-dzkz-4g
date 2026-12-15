package com.mwd.android.dzkz;

import android.app.Fragment;
import android.os.Bundle;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;

import com.mwd.android.dzkz.databinding.ActivityUserInfoBinding;

import org.json.JSONObject;

public class UserInfoFragment extends Fragment {
    private ActivityUserInfoBinding binding;

    @Override public View onCreateView(LayoutInflater inflater, ViewGroup container, Bundle state) {
        binding = ActivityUserInfoBinding.inflate(inflater, container, false);
        MainActivity activity = (MainActivity) getActivity();
        Api api = activity.getApi();
        binding.back.setOnClickListener(view -> activity.showHome());
        binding.save.setOnClickListener(view -> {
            String current = binding.currentPassword.getText().toString();
            String next = binding.newPassword.getText().toString();
            String confirm = binding.confirmPassword.getText().toString();
            if (current.length() < 8 || current.length() > 128) {
                binding.currentPassword.setError(getString(R.string.password_format_error));
                return;
            }
            if (next.length() < 8 || next.length() > 128) {
                binding.newPassword.setError(getString(R.string.password_format_error));
                return;
            }
            if (!next.equals(confirm)) {
                binding.confirmPassword.setError(getString(R.string.password_mismatch));
                return;
            }
            activity.execute(() -> api.request("changePassword", new JSONObject()
                .put("currentPassword", current).put("newPassword", next)), result -> {
                    if (binding == null || getActivity() != activity || activity.getApi() != api) return;
                    binding.currentPassword.setText("");
                    binding.newPassword.setText("");
                    binding.confirmPassword.setText("");
                    activity.message(getString(R.string.password_changed));
                });
        });
        if (api != null) {
            activity.execute(() -> api.request("userInfo", null), result -> {
                if (binding == null || getActivity() != activity || activity.getApi() != api) return;
                binding.username.setText(new JSONObject(result).getString("username"));
            });
        }
        return binding.getRoot();
    }

    @Override public void onDestroyView() {
        binding = null;
        super.onDestroyView();
    }
}
