#include "records.h"

#ifdef __XC8
#include "peripherals/pic_header.h"
#include "peripherals/nonvolatile_memory.h"
#define EEPROM_BYTES _EEPROMSIZE
#else
// The host test supplies a byte array at the same read/write boundary.
extern const uint16_t EEPROM_BYTES;
extern uint8_t internal_eeprom_read(uint16_t address);
extern void internal_eeprom_write(uint16_t address, uint8_t data);
#endif

/* ************************************************************************** */

static uint16_t nextAddress;

bool record_init(record_t *record, uint16_t size, uint16_t copies, uint16_t headerMax) {
    record->size = 0;
    // Check before narrowing. The product of two bytes fits in uint16_t.
    if (!size || size > 255 || copies < 2 || copies > 255 || headerMax > 126)
        return false;
    uint16_t bytes = size * copies;
    if (bytes > EEPROM_BYTES - nextAddress)
        return false;

    record->address = nextAddress;
    record->size = size;
    record->copies = copies;
    record->headerMax = headerMax;
    nextAddress += bytes;
    return true;
}

/* ************************************************************************** */
/*  After 23 saves into eight slots, the high bits of their first bytes are:

        0 0 0 0 0 0 0 1
                    ^ newest

    Stop at the first different lap or unused slot. The last slot we passed
    is the newest. Only wrapping to the beginning changes the lap bit.

    Write the first byte LAST. Until then the slot still looks unused (0xff)
    or one lap behind, so we never have to invalidate the previous record.
*/
#define LAP_BIT 0x80
#define HEADER_MASK 0x7f
#define NO_RECORD UINT16_MAX

static uint16_t last_slot(const record_t *record) {
    return record->address + (uint16_t)(record->copies - 1) * record->size;
}

static uint16_t current_slot(const record_t *record) {
    uint16_t address = record->address;
    uint16_t last = last_slot(record);
    uint8_t first = internal_eeprom_read(address);
    if ((first & HEADER_MASK) > record->headerMax) {
        // Erased EEPROM, or an interrupted header write at wraparound.
        if ((internal_eeprom_read(last) & HEADER_MASK) <= record->headerMax)
            return last;
        return NO_RECORD;
    }

    while (address < last) {
        uint8_t header = internal_eeprom_read(address + record->size);
        if ((header & HEADER_MASK) > record->headerMax || ((header ^ first) & LAP_BIT))
            break;
        address += record->size;
    }
    return address;
}

bool load_record(const record_t *record, void *destination) {
    if (!record->size)
        return false;
    uint16_t address = current_slot(record);
    if (address == NO_RECORD)
        return false;

    uint8_t *data = destination;
    data[0] = internal_eeprom_read(address) & HEADER_MASK;
    for (uint8_t i = 1; i < record->size; i++)
        data[i] = internal_eeprom_read(address + i);
    return true;
}

bool store_record(const record_t *record, const void *source) {
    const uint8_t *data = source;
    if (!record->size || data[0] > record->headerMax)
        return false;

    uint16_t address = current_slot(record);
    uint8_t lap = 0;
    if (address == NO_RECORD) {
        address = record->address;
    } else {
        uint8_t header = internal_eeprom_read(address);
        if ((header & HEADER_MASK) == data[0]) {
            uint8_t i = 1;
            while (i < record->size && internal_eeprom_read(address + i) == data[i])
                i++;
            if (i == record->size)
                return true;
        }

        lap = header & LAP_BIT;
        if (address == last_slot(record)) {
            address = record->address;
            lap ^= LAP_BIT;
        } else {
            address += record->size;
        }
    }

    for (uint8_t i = 1; i < record->size; i++)
        internal_eeprom_write(address + i, data[i]);
    internal_eeprom_write(address, data[0] | lap);
    return true;
}
