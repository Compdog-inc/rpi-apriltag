#pragma once

#include <chrono>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>

#include "apriltag/ApriltagFieldLayout.h"
#include "control/CameraPreferences.h"
#include "pipeline/Pipeline.h"

using PipelineMap = std::unordered_map<std::string, std::shared_ptr<Pipeline>>;

nlohmann::json makeDeviceState(const CameraPreferencesMap& preferences,
                               const PipelineMap& pipelines,
                               const std::unordered_set<std::string>& connectedDevices,
                               const ApriltagFieldLayout& fieldLayout,
                               const nlohmann::json& fieldTags,
                               std::chrono::steady_clock::time_point processStarted);
