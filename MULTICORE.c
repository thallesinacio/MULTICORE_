#include <stdio.h>
#include "pico/stdlib.h"
#include "pico/multicore.h"
#include "hardware/adc.h"
#include "hardware/i2c.h"
#include <math.h>

#include "lib/aht20.h"
#include "lib/bmp280.h"
#include "lib/ssd1306.h"
#include "lib/font.h"

AHT20_Data data;
struct bmp280_calib_param params;
int32_t raw_temp_bmp;
int32_t raw_pressure;
ssd1306_t ssd;

// Leds
#define LED_BLUE_PIN 12             
#define LED_GREEN_PIN 11                
#define LED_RED_PIN 13  

typedef struct {
    float altitude;
    float temp_bmp;
    float temp_aht;
    float humidity_aht;
} sensor_data_t;


// MODIFICADO: Removemos as variáveis globais 'volatile'
// Elas não são mais necessárias, pois usaremos a FIFO.
// volatile float g_altitude = 0.0f;
// volatile float g_temp_bmp = 0.0f;
// volatile float g_temp_aht = 0.0f;
// volatile float g_temp_media = 0.0f; // Esta variável nem era usada no Core 1
// volatile float g_humidity_aht = 0.0f;

char str_temp_bmp[10], str_altitude[10], str_temp_aht[10], str_humidity_aht[10];
bool cor = true;

#define I2C_PORT i2c0
#define I2C_SDA 0
#define I2C_SCL 1
#define SEA_LEVEL_PRESSURE 101995.0
#define I2C_PORT_DISP i2c1
#define I2C_SDA_DISP 14
#define I2C_SCL_DISP 15
#define endereco 0x3C
#ifndef WIDTH
#define WIDTH 128
#endif
#ifndef HEIGHT
#define HEIGHT 64
#endif

void core1_entry()
{
    // NOVO: Criamos uma variável local para receber os dados
    sensor_data_t received_data;
    
    i2c_init(I2C_PORT_DISP, 400 * 1000);
    gpio_set_function(I2C_SDA_DISP, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL_DISP, GPIO_FUNC_I2C);
    gpio_pull_up(I2C_SDA_DISP);
    gpio_pull_up(I2C_SCL_DISP);
    
    // A variável 'ssd' ainda é global, mas é inicializada e usada apenas aqui
    ssd1306_init(&ssd, WIDTH, HEIGHT, false, endereco, I2C_PORT_DISP);
    ssd1306_config(&ssd);
    ssd1306_fill(&ssd, false);
    ssd1306_send_data(&ssd);

    gpio_init(LED_BLUE_PIN);
    gpio_init(LED_GREEN_PIN);
    gpio_init(LED_RED_PIN);
    gpio_set_dir(LED_BLUE_PIN, GPIO_OUT);
    gpio_set_dir(LED_GREEN_PIN, GPIO_OUT);
    gpio_set_dir(LED_RED_PIN, GPIO_OUT);

    // NOVO: Criamos um ponteiro de 'uint32_t' para nos ajudar
    // a preencher a struct 'received_data' a partir da FIFO.
    // Isso nos permite tratar os 16 bytes da struct como 4x 32-bit (uint32_t).
    uint32_t *p_data = (uint32_t *)&received_data;

    sleep_ms(500);
    
    while (true)
    {
        p_data[0] = multicore_fifo_pop_blocking(); // Recebe os 4 bytes do altitude
        p_data[1] = multicore_fifo_pop_blocking(); // Recebe os 4 bytes do temp_bmp
        p_data[2] = multicore_fifo_pop_blocking(); // Recebe os 4 bytes do temp_aht
        p_data[3] = multicore_fifo_pop_blocking(); // Recebe os 4 bytes do humidity_aht

        sprintf(str_temp_bmp, "%.1fC", received_data.temp_bmp);
        sprintf(str_altitude, "%.0fm", received_data.altitude);
        sprintf(str_temp_aht, "%.1fC", received_data.temp_aht);
        sprintf(str_humidity_aht, "%.1f%%", received_data.humidity_aht);

        ssd1306_fill(&ssd, !cor);
        ssd1306_rect(&ssd, 3, 3, 122, 60, cor, !cor);
        ssd1306_line(&ssd, 3, 25, 123, 25, cor);
        ssd1306_line(&ssd, 3, 37, 123, 37, cor);
        ssd1306_draw_string(&ssd, "CEPEDI   TIC37", 8, 6);
        ssd1306_draw_string(&ssd, "EMBARCATECH", 20, 16);
        ssd1306_draw_string(&ssd, "BMP280   AHT20", 10, 28);
        ssd1306_line(&ssd, 63, 25, 63, 60, cor);
        ssd1306_draw_string(&ssd, str_temp_bmp, 14, 41);
        ssd1306_draw_string(&ssd, str_altitude, 14, 52);
        ssd1306_draw_string(&ssd, str_temp_aht, 73, 41);
        ssd1306_draw_string(&ssd, str_humidity_aht, 73, 52);
        ssd1306_send_data(&ssd);

        if(((received_data.temp_bmp + received_data.temp_aht) / 2) >= 30) {
            gpio_put(LED_RED_PIN,true);
            gpio_put(LED_GREEN_PIN,false);
            gpio_put(LED_BLUE_PIN,false);
        } else if (((received_data.temp_bmp + received_data.temp_aht) / 2) <= 22) {
            gpio_put(LED_BLUE_PIN,true);
            gpio_put(LED_GREEN_PIN,false);
            gpio_put(LED_RED_PIN,false);
        } else {
            gpio_put(LED_GREEN_PIN,true);
            gpio_put(LED_BLUE_PIN,false);
            gpio_put(LED_RED_PIN,false);
        }
    }
}


// Trecho para modo BOOTSEL com botão B
#include "pico/bootrom.h"
#define botaoB 6
void gpio_irq_handler(uint gpio, uint32_t events)
{
    reset_usb_boot(0, 0);
}

double calculate_altitude(double pressure) {
    return 44330.0 * (1.0 - pow(pressure / SEA_LEVEL_PRESSURE, 0.1903));
}

int main()
{
    // Para ser utilizado o modo BOOTSEL com botão B
    gpio_init(botaoB);
    gpio_set_dir(botaoB, GPIO_IN);
    gpio_pull_up(botaoB);
    gpio_set_irq_enabled_with_callback(botaoB, GPIO_IRQ_EDGE_FALL, true, &gpio_irq_handler);
    // Fim do trecho para modo BOOTSEL com botão B

    stdio_init_all();
    adc_init();
    adc_gpio_init(26);      // Configura GPIO26 como entrada ADC
    adc_select_input(0);    // Canal ADC 0 (GPIO26)
    multicore_launch_core1(core1_entry);

    i2c_init(I2C_PORT, 400 * 1000);
    gpio_set_function(I2C_SDA, GPIO_FUNC_I2C);
    gpio_set_function(I2C_SCL, GPIO_FUNC_I2C);
    gpio_pull_up(I2C_SDA);
    gpio_pull_up(I2C_SCL);

    bmp280_init(I2C_PORT);
    bmp280_get_calib_params(I2C_PORT, &params);
    aht20_reset(I2C_PORT);
    aht20_init(I2C_PORT);

    while (true)
    {
        // Leitura dos sensores
        bmp280_read_raw(I2C_PORT, &raw_temp_bmp, &raw_pressure);
        int32_t temperature = bmp280_convert_temp(raw_temp_bmp, &params);
        int32_t pressure = bmp280_convert_pressure(raw_pressure, raw_temp_bmp, &params);
        double altitude = calculate_altitude(pressure);
        bool aht_ok = aht20_read(I2C_PORT, &data);
        

        sensor_data_t data_packet;
        data_packet.altitude = altitude;
        data_packet.temp_bmp = temperature / 100.0;

        if (aht_ok) {
            data_packet.temp_aht = data.temperature;
            data_packet.humidity_aht = data.humidity;
            // float g_temp_media = (data_packet.temp_bmp + data_packet.temp_aht) / 2.0f;
        } else {
            data_packet.temp_aht = 0.0; 
            data_packet.humidity_aht = 0.0;
        }

        uint32_t *p_data = (uint32_t *)&data_packet;

        multicore_fifo_push_blocking(p_data[0]); // Envia os 4 bytes do altitude
        multicore_fifo_push_blocking(p_data[1]); // Envia os 4 bytes do temp_bmp
        multicore_fifo_push_blocking(p_data[2]); // Envia os 4 bytes do temp_aht
        multicore_fifo_push_blocking(p_data[3]); // Envia os 4 bytes do humidity_aht

        sleep_ms(1000);
    }
}