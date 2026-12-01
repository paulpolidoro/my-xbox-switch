#pragma once

namespace lunar::auth {

enum class AuthFailureKind {
    None,
    Network,
    Rejected,
    Unavailable,
};

enum class SavedSessionCheck {
    Connected,
    Expired,
    Offline,
};

enum class ServiceProbe {
    Accepted,
    Unauthorized,
    Offline,
};

struct StartupSessionInput {
    bool refresh_succeeded = false;
    AuthFailureKind refresh_failure = AuthFailureKind::None;
    bool has_streaming_tokens = false;
    ServiceProbe probe = ServiceProbe::Offline;
    bool retried = false;
    bool retry_succeeded = false;
    AuthFailureKind retry_failure = AuthFailureKind::None;
    ServiceProbe retry_probe = ServiceProbe::Offline;
};

inline ServiceProbe classifyServiceProbe(int status, bool network_error) {
    if (network_error || status == 0 || status >= 500) return ServiceProbe::Offline;
    if (status == 200) return ServiceProbe::Accepted;
    if (status == 401 || status == 403) return ServiceProbe::Unauthorized;
    return ServiceProbe::Offline;
}

inline SavedSessionCheck classifyStartupSession(const StartupSessionInput& in) {
    if (!in.refresh_succeeded &&
        in.refresh_failure == AuthFailureKind::Rejected) {
        return SavedSessionCheck::Expired;
    }
    if (!in.refresh_succeeded && !in.has_streaming_tokens) {
        return SavedSessionCheck::Offline;
    }
    if (in.probe == ServiceProbe::Accepted) return SavedSessionCheck::Connected;
    if (in.probe == ServiceProbe::Offline) return SavedSessionCheck::Offline;
    if (!in.retried) return SavedSessionCheck::Expired;
    if (!in.retry_succeeded) {
        if (in.retry_failure == AuthFailureKind::Network ||
            in.retry_failure == AuthFailureKind::Unavailable) {
            return SavedSessionCheck::Offline;
        }
        return SavedSessionCheck::Expired;
    }
    if (in.retry_probe == ServiceProbe::Accepted) return SavedSessionCheck::Connected;
    if (in.retry_probe == ServiceProbe::Offline) return SavedSessionCheck::Offline;
    return SavedSessionCheck::Expired;
}

} // namespace lunar::auth
