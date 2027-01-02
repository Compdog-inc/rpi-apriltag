#pragma once

#include <nlohmann/json.hpp>
#include <string>

class Pipeline {
public:
    virtual ~Pipeline() = default;

    virtual const std::string& getId() const = 0;
    virtual void start() = 0;
    virtual void stop() = 0;
    virtual nlohmann::json snapshot() const = 0;
};
