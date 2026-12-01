#include "radio_port.h"
#include "driver/gpio.h"
#include "driver/spi_master.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"

typedef struct {
    int sclk, miso, mosi, cs;
    bool bus_initialized;
    spi_device_handle_t spi;
} spi_port_t;

static spi_port_t port;

static void delay_us(void *context, unsigned us)
{
    (void)context;
    esp_rom_delay_us(us);
}

static bool wait_ready(const spi_port_t *p)
{
    int64_t deadline = esp_timer_get_time() + 2000;
    while (gpio_get_level(p->miso)) {
        if (esp_timer_get_time() >= deadline) {
            return false;
        }
    }
    return true;
}

static bool transfer(void *context, const uint8_t *tx, uint8_t *rx, size_t length)
{
    spi_port_t *p = context;
    if (!p->spi || length == 0 || length > 2) {
        return false;
    }
    spi_transaction_t transaction = {
        .flags = SPI_TRANS_USE_TXDATA | SPI_TRANS_USE_RXDATA,
        .length = length * 8,
    };
    for (size_t i = 0; i < length; ++i) {
        transaction.tx_data[i] = tx[i];
    }
    gpio_set_level(p->cs, 0);
    bool ok = wait_ready(p) && spi_device_polling_transmit(p->spi, &transaction) == ESP_OK;
    if (ok && length == 1 && tx[0] == 0x30) {
        /* After SRES, TI requires waiting for SO low before releasing CSn. */
        esp_rom_delay_us(1);
        ok = wait_ready(p);
    }
    gpio_set_level(p->cs, 1);
    if (ok && rx) {
        for (size_t i = 0; i < length; ++i) {
            rx[i] = transaction.rx_data[i];
        }
    }
    return ok;
}

static bool prepare_reset(void *context)
{
    spi_port_t *p = context;
    if (p->spi) {
        if (spi_bus_remove_device(p->spi) != ESP_OK) {
            return false;
        }
        p->spi = NULL;
    }
    if (p->bus_initialized) {
        if (spi_bus_free(SPI2_HOST) != ESP_OK) {
            return false;
        }
        p->bus_initialized = false;
    }

    /* TI manual reset sequence. Keep CSn inactive while switching pin mux. */
    gpio_set_level(p->cs, 1);
    gpio_set_direction(p->cs, GPIO_MODE_OUTPUT);
    gpio_set_level(p->sclk, 1);
    gpio_set_direction(p->sclk, GPIO_MODE_OUTPUT);
    gpio_set_level(p->mosi, 0);
    gpio_set_direction(p->mosi, GPIO_MODE_OUTPUT);
    gpio_set_direction(p->miso, GPIO_MODE_INPUT);
    gpio_set_pull_mode(p->miso, GPIO_PULLUP_ONLY);
    gpio_set_level(p->cs, 0);
    esp_rom_delay_us(10);
    gpio_set_level(p->cs, 1);
    esp_rom_delay_us(50);

    const spi_bus_config_t bus = {
        .sclk_io_num = p->sclk,
        .miso_io_num = p->miso,
        .mosi_io_num = p->mosi,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4,
    };
    if (spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_DISABLED) != ESP_OK) {
        return false;
    }
    p->bus_initialized = true;
    gpio_set_pull_mode(p->miso, GPIO_PULLUP_ONLY);
    const spi_device_interface_config_t dev = {
        .clock_speed_hz = 1000000,
        .mode = 0,
        .spics_io_num = -1,
        .queue_size = 1,
    };
    return spi_bus_add_device(SPI2_HOST, &dev, &p->spi) == ESP_OK;
}

cc1101_bus_t radio_port(int sclk, int miso, int mosi, int cs)
{
    port = (spi_port_t){.sclk = sclk, .miso = miso, .mosi = mosi, .cs = cs};
    return (cc1101_bus_t){&port, transfer, prepare_reset, delay_us};
}
