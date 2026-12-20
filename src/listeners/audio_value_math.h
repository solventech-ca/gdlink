#pragma once

#include <algorithm>
#include <cmath>

namespace gdlink_audio_value {

inline double normalize_db(double peak_db, double minimum_db, double maximum_db, double sensitivity) {
    if (!std::isfinite(peak_db) || !std::isfinite(minimum_db) || !std::isfinite(maximum_db) ||
            !std::isfinite(sensitivity) || maximum_db <= minimum_db) {
        return 0.0;
    }
    const double level = std::clamp((peak_db - minimum_db) / (maximum_db - minimum_db), 0.0, 1.0);
    return std::clamp(level * std::max(0.0, sensitivity), 0.0, 1.0);
}

inline double smooth(double current, double target, double delta_seconds, double time_constant_seconds) {
    const double safe_target = std::clamp(target, 0.0, 1.0);
    if (!std::isfinite(delta_seconds) || delta_seconds <= 0.0) { return std::clamp(current, 0.0, 1.0); }
    if (!std::isfinite(time_constant_seconds) || time_constant_seconds <= 0.0) { return safe_target; }
    const double alpha = -std::expm1(-delta_seconds / time_constant_seconds);
    return std::clamp(current + (safe_target - current) * alpha, 0.0, 1.0);
}

inline bool is_active(double level, double threshold) { return level >= threshold; }

} // namespace gdlink_audio_value
