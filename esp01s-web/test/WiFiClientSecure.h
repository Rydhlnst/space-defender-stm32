#pragma once
namespace BearSSL {
struct Session {};
struct WiFiClientSecure { void setInsecure() {} void setSession(Session *) {} };
}
