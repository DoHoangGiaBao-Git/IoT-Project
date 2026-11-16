#include <cstdio>
#include "../actuator-node/include/self_test.h"

int main() {
    unsigned passed = 0, failed = 0;
    actuator::checkLogic([&](bool ok, const char* name) {
        std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
        if (ok) ++passed; else ++failed;
    });
    std::printf("passed=%u failed=%u\n", passed, failed);
    return failed ? 1 : 0;
}
