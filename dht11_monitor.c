#include "platform.h"
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "uart.h"
#include "queue.h"
#include "delay.h"
#include "timer.h"
#include "gpio.h"

#define BUFF_SIZE           128
#define CMD_BUFFER_SIZE     100
#define DHT11_SAMPLES       300
#define DEFAULT_INTERVAL_S  2
#define ALT_INTERVAL_S      5

typedef struct {
    uint8_t humidity_int;
    uint8_t humidity_dec;
    uint8_t temperature_int;
    uint8_t temperature_dec;
    uint8_t valid;  /* 1 = checksum OK, 0 = ERROR */
} DHT11_Data;

/* Global state flags shared between ISRs and main loop */
Queue rx_queue;
volatile int corr_pass    = 1;
volatile int flag_a       = 0;
volatile int flag_b       = 0;
volatile int flag_c       = 0;
volatile int flag_d       = 0;
volatile int timeout_flag = DEFAULT_INTERVAL_S;
volatile int timer_flag   = 0;
volatile int button_flag  = 0;
volatile int btn_count    = 0;
volatile int commands     = 0;
volatile int status_flag  = 0;

int mode = 1; /* 1: Humidity, 2: Temperature, 3: Both */
char cmd_buffer[CMD_BUFFER_SIZE];
uint8_t cmd_index = 0;

/* Sample DHT11 single-wire bus at ~10 us intervals */
int* dht_sampling(void) {
    static int bits[DHT11_SAMPLES];

    timer_disable(); /* Prevent timer ISR jitter during critical pulse timing */
    gpio_set_mode(PC_0, Output);
    gpio_set(PC_0, 0);
    delay_ms(18);    /* Host start signal: pull low for at least 18 ms */
    gpio_set_mode(PC_0, PullUp);

    for (int i = 0; i < DHT11_SAMPLES; i++) {
        bits[i] = gpio_get(PC_0);
        delay_us(10);
    }

    return bits;
}

/* Decode 40-bit DHT11 payload from sampled pulse train and verify checksum */
DHT11_Data process_dht11_bits(int *bits, int size, int output_mode) {
    DHT11_Data result = {0};
    uint8_t data[5] = {0};
    int i = 0;

    /* Skip initial bus idle high, sensor response low (80 us), and response high (80 us) */
    while (i < size && bits[i] == 1) i++;
    while (i < size && bits[i] == 0) i++;
    while (i < size && bits[i] == 1) i++;

    /* Reconstruct 5 bytes (40 bits) based on high-pulse duration */
    int bit_index = 0;
    while (i < size && bit_index < 40) {
        while (i < size && bits[i] == 0) i++; /* Skip 50 us bit-start low */

        int pulse_len = 0;
        while (i < size && bits[i] == 1) {
            pulse_len++;
            i++;
        }

        /* High pulse ~70 us (3-5 samples) -> logic '1'; ~26-28 us -> logic '0' */
        int logic_bit = (pulse_len >= 3 && pulse_len <= 5) ? 1 : 0;

        data[bit_index / 8] <<= 1;
        data[bit_index / 8] |= logic_bit;
        bit_index++;
    }

    result.humidity_int    = data[0];
    result.humidity_dec    = data[1];
    result.temperature_int = data[2];
    result.temperature_dec = data[3];

    char msg[64];
    uint8_t checksum = data[0] + data[1] + data[2] + data[3];

    if (checksum == data[4]) {
        result.valid = 1;
        if (output_mode == 1) {
            sprintf(msg, "Humidity: %d.%d %%\r\n", data[0], data[1]);
            uart_print(msg);
        } else if (output_mode == 2) {
            sprintf(msg, "Temperature: %d.%d C\r\n", data[2], data[3]);
            uart_print(msg);
        } else if (output_mode == 3) {
            sprintf(msg, "Humidity: %d.%d %%\r\nTemperature: %d.%d C\r\n",
                    data[0], data[1], data[2], data[3]);
            uart_print(msg);
        }
    } else {
        result.valid = 0;
        uart_print("Checksum ERROR\r\n");
    }

    return result;
}

/* UART RX Interrupt Service Routine: parses CLI commands and enqueues characters */
void uart_rx_isr(uint8_t rx) {
    if (commands == 1) {
        switch (rx) {
            case 'a': flag_a = 1; break;
            case 'b': flag_b = 1; break;
            case 'c': flag_c = 1; break;
            case 'd': flag_d = 1; break;
            default: break;
        }

        /* Check for multi-character "status" command terminated by Enter */
        if (rx == '\r' || rx == '\n') {
            if (cmd_index >= 6 &&
                strncmp(&cmd_buffer[cmd_index - 6], "status", 6) == 0) {
                status_flag = 1;
            }
            cmd_index = 0;
        } else {
            if (cmd_index < CMD_BUFFER_SIZE - 1) {
                cmd_buffer[cmd_index++] = (char)rx;
            } else {
                cmd_index = 0;
            }
        }
    }

    if (rx <= 0x7F) {
        queue_enqueue(&rx_queue, rx);
    }
}

/* External GPIO Interrupt (Capacitive Touch Sensor): toggles operating mode */
void button_isr(int status) {
    (void)status;
    button_flag = (button_flag == 1) ? 0 : 1;
    btn_count++;

    if (btn_count % 3 == 0) {
        timeout_flag = ALT_INTERVAL_S;
    }
}

/* Periodic 1-second Timer ISR */
void timer_irq_handler(void) {
    timer_flag++;
}

int main(void) {
    const char password[] = "p";
    char msg[64];
    int t = 0, h = 0;
    int alert_count = 0;
    int new_alert   = 0;
    int new_panic   = 0;
    int panic_count = 0;

    __enable_irq();

    /* Configure Capacitive Touch Sensor (PA_4) */
    gpio_set_callback(PA_4, button_isr);
    gpio_set_mode(PA_4, PullUp);
    gpio_set_trigger(PA_4, Rising);

    /* Configure Status LED (PC_1) */
    gpio_set_mode(PC_1, Output);

    /* Configure 1-second Hardware Timer */
    timer_init(1000000);
    timer_set_callback(timer_irq_handler);

    /* Configure UART (115200 baud) and RX FIFO Queue */
    uint8_t rx_char = 0;
    char buff[BUFF_SIZE];
    uint32_t buff_index = 0;

    queue_init(&rx_queue, BUFF_SIZE);
    uart_init(115200);
    uart_set_rx_callback(uart_rx_isr);
    uart_enable();

    uart_print("\r\n");

    /* Authentication Loop */
    while (1) {
        uart_print("Password: ");
        buff_index = 0;

        do {
            while (!queue_dequeue(&rx_queue, &rx_char)) {
                __WFI(); /* Enter low-power sleep while waiting for UART RX interrupt */
            }

            if (rx_char == 0x7F) { /* Backspace handling */
                if (buff_index > 0) {
                    buff_index--;
                    uart_tx(rx_char);
                }
            } else {
                buff[buff_index++] = (char)rx_char;
                uart_tx(rx_char);
            }
        } while (rx_char != '\r' && buff_index < BUFF_SIZE);

        buff[buff_index - 1] = '\0';
        uart_print("\r\n");

        if (buff_index >= BUFF_SIZE) {
            uart_print("Buffer overflow detected.\r\n");
        }

        if (strcmp(buff, password) == 0) {
            uart_print("Environmental Monitoring System\r\n"
                       "Commands:\r\n"
                       "  a: Decrease sampling period (-1s)\r\n"
                       "  b: Increase sampling period (+1s)\r\n"
                       "  c: Cycle output mode (Humidity / Temp / Both)\r\n"
                       "  d: Print last cached measurements\r\n"
                       "  status + Enter: Show system state\r\n");
            break;
        } else {
            uart_print("Wrong password.\r\n");
        }
    }

    uart_print("Authenticated successfully.\r\n");
    commands = 1;

    /* Main Acquisition & Telemetry Loop */
    while (1) {
        DHT11_Data data = process_dht11_bits(dht_sampling(), DHT11_SAMPLES, mode);
        if (data.valid) {
            t = data.temperature_int;
            h = data.humidity_int;
        }

        new_alert = 1;
        new_panic = 1;

        timer_enable();
        timer_flag = 0;

        while (timer_flag <= timeout_flag) {
            if (flag_a == 1) {
                flag_a = 0;
                if (timeout_flag > 2) {
                    timeout_flag--;
                }
                uart_print("Sampling interval decreased.\r\n");
            }

            if (flag_b == 1) {
                flag_b = 0;
                if (timeout_flag < 10) {
                    timeout_flag++;
                }
                uart_print("Sampling interval increased.\r\n");
            }

            if (flag_c == 1) {
                flag_c = 0;
                mode = (mode % 3) + 1;
                uart_print("Output mode switched.\r\n");
            }

            if (flag_d == 1) {
                flag_d = 0;
                sprintf(msg, "Cached -> %d C, %d %%\r\n", t, h);
                uart_print(msg);
            }

            /* Mode B: Visual LED alert when thresholds are exceeded */
            if (button_flag == 1) {
                if (t > 25 || h > 60) {
                    alert_count = 5;
                }
                if (new_alert == 1 && alert_count > 0) {
                    alert_count--;
                }
                if (alert_count > 0) {
                    gpio_set(PC_1, 1);
                    delay_ms(500);
                    gpio_set(PC_1, 0);
                    delay_ms(500);
                    new_alert = 0;
                }
            }

            /* Critical threshold failsafe: trigger NVIC reset after 3 consecutive breaches */
            if (t > 35 || h > 80) {
                if (new_panic == 1) {
                    panic_count++;
                    new_panic = 0;
                }
            } else {
                panic_count = 0;
            }

            if (panic_count >= 3) {
                uart_print("Critical threshold exceeded. Triggering software reset...\r\n");
                NVIC_SystemReset();
            }

            if (status_flag == 1) {
                status_flag = 0;
                char status_mode = (button_flag == 0) ? 'A' : 'B';
                sprintf(msg, "Mode %c | %d C, %d %% | Button count: %d\r\n",
                        status_mode, t, h, btn_count);
                uart_print(msg);
            }
        }
    }
}
