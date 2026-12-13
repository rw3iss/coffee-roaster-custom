// The JSON API shared by every link (USB, Bluetooth). Request in, response out; see protocol/PROTOCOL.md.
#pragma once
#include <string>
#include "Link.h"

namespace services {

class Api {
public:
    // One request line ({"id":1,"cmd":"status"}). Returns the response line (empty: none).
    static std::string handle(const std::string& line, Link& from);
    static std::string statusEvent();  // {"event":"status","data":{...}}
    static constexpr int kProtocolVersion = 1;
};

}  // namespace services
