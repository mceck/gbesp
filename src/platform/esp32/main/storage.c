#include <string.h>
#include "esp_partition.h"
#include "platform.h"

// Partizione "save": un settore con l'header della ROM a cui appartiene il
// salvataggio, poi i dati
#define SECTOR 4096
#define HEADER_OFFSET 0x134 // titolo, tipo e checksum della ROM
#define HEADER_SIZE   0x1C

extern const uint8_t rom_start[] asm("_binary_rom_start");
extern const uint8_t rom_end[] asm("_binary_rom_end");

static const esp_partition_t *partition;
static uint8_t sector[SECTOR];

bool rom_load(GBE_Cartridge *cart) {
    return gbe_cartridge_init(cart, rom_start, rom_end - rom_start);
}

// Riscrive solo i settori cambiati, per non consumare la flash
static void write_sector(size_t offset, const uint8_t *data, size_t size) {
    ESP_ERROR_CHECK(esp_partition_read(partition, offset, sector, size));
    if (memcmp(sector, data, size) == 0) return;
    ESP_ERROR_CHECK(esp_partition_erase_range(partition, offset, SECTOR));
    ESP_ERROR_CHECK(esp_partition_write(partition, offset, data, size));
}

void save_load(GBE_Cartridge *cart) {
    if (cart->save_size == 0) return;
    partition = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "save");
    assert(partition && SECTOR + cart->save_size <= partition->size);

    uint8_t header[HEADER_SIZE];
    ESP_ERROR_CHECK(esp_partition_read(partition, 0, header, HEADER_SIZE));
    if (memcmp(header, cart->rom + HEADER_OFFSET, HEADER_SIZE) != 0) return; // di un altro gioco
    ESP_ERROR_CHECK(esp_partition_read(partition, SECTOR, cart->ram, cart->save_size));
}

void save_store(const GBE_Cartridge *cart) {
    if (cart->save_size == 0) return;
    for (size_t done = 0; done < cart->save_size; done += SECTOR) {
        size_t left = cart->save_size - done;
        write_sector(SECTOR + done, cart->ram + done, left < SECTOR ? left : SECTOR);
    }
    write_sector(0, cart->rom + HEADER_OFFSET, HEADER_SIZE);
}
