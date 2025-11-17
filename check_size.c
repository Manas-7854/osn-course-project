#include <stdio.h>
#include "../common/protocol.h"

int main() {
    printf("MessageHeader: %lu\n", sizeof(MessageHeader));
    printf("ClientRegisterMsg: %lu\n", sizeof(ClientRegisterMsg));
    return 0;
}
