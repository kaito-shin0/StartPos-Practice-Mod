#pragma once
#include "RunReports.hpp"
#include <matjson.hpp>

namespace sp::discord {
    matjson::Value buildPayload(ProgressReport const& report);
}