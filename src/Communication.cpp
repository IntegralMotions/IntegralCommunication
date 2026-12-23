#include "IntegralCommunication/Communication.h"

size_t Communication::write(const uint8_t* data, size_t size) {
    return writeImpl(data, size);
}

size_t Communication::available() {
    return availableImpl();
}

size_t Communication::read(uint8_t* data, size_t size) {
    return readImpl(data, size);
}
