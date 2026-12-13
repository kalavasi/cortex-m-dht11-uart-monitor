# cortex-m-dht11-uart-monitor
Interrupt-driven environmental monitoring firmware in Embedded C featuring a custom DHT11 pulse-width decoder, UART CLI with FIFO queue, and NVIC safety reset.

# Embedded Environmental Monitoring & Telemetry System

Interrupt-driven embedded C firmware developed for an **ARM Cortex-M** microcontroller. The system implements a custom software protocol decoder for the **DHT11** temperature and humidity sensor alongside an interactive, authenticated **UART Command-Line Interface (CLI)** and hardware safety mechanisms.

## Key Features

* **Custom DHT11 Software Decoder:**
  * Performs microsecond-level pulse-width sampling ($10\,\mu\text{s}$ intervals) over a single-wire GPIO interface.
  * Reconstructs the 40-bit sensor payload via bit-shifting and validates data integrity using the 8-bit checksum.
* **Interrupt-Driven UART CLI & Authentication:**
  * Non-blocking serial reception (`uart_rx_isr`) decoupled via a **FIFO receive queue** (`rx_queue`) to keep ISR execution minimal.
  * Supports password authentication followed by real-time commands (`a`–`d`, `status`) to dynamically adjust sampling intervals, toggle telemetry output modes, and query system state.
* **Event-Driven Peripherals & Safety Failsafe:**
  * Handles external GPIO interrupts (capacitive touch sensor) for operating mode switching and periodic 1-second timer ISRs for non-blocking scheduling.
  * Utilizes low-power wait states (`__WFI()`) while idling for serial input.
  * Triggers visual LED warnings and an automated **NVIC software reset** (`NVIC_SystemReset()`) upon consecutive critical threshold breaches ($T > 35^\circ\text{C}$ or $H > 80\%$).

## Project Structure

```text
└── dht11_monitor.c   # DHT11 pulse decoder, UART/GPIO/Timer ISRs, CLI & safety logic
