#pragma once

#include <string>
#include <vector>

namespace field_layout {
    inline const std::string field2027Override = "2027 Override";
    inline std::vector<std::string> available() {
        return {field2027Override};
    }
}  // namespace field_layout
