// ===============================================================
// @file main.cpp
// @brief ESP32 FreeRTOS task scheduling demo using queues,
//        semaphores, mutexes, and stack-depth monitoring.
// ===============================================================
//
// Project purpose:
// This program demonstrates basic FreeRTOS concepts on an ESP32.
// It creates four tasks:
//
// 1. Producer Task
//    - Creates fake sensor data
//    - Sends the data into a queue
//    - Signals an event every 5 packets using a binary semaphore
//
// 2. Consumer Task
//    - Waits for data from the queue
//    - Prints received packets
//
// 3. Event Task
//    - Sleeps until the producer gives a semaphore
//    - Demonstrates event-based task wakeup
//
// 4. Monitor Task
//    - Prints stack high-water marks for each task
//    - Helps check whether task stack sizes are safe
//
// RTOS concepts shown:
// - Queue: transfers structured data between tasks
// - Binary semaphore: signals that an event happened
// - Mutex: protects Serial output from multiple tasks printing at once
// - Task priorities/delays: demonstrates scheduler behavior
// - Stack high-water marks: shows remaining stack space
// ===============================================================

#include <Arduino.h>

// ===============================================================
// Data Types
// ===============================================================

// This struct represents one fake sensor reading.
// The producer task creates this packet, then sends it through a queue.
// The consumer task receives a copy of this packet from the queue.
typedef struct {
    uint32_t packet_id;      // Packet counter number
    float temperature;       // Fake temperature value
    uint32_t timestamp_ms;   // Time when packet was created
} sensor_packet_t;


// ===============================================================
// FreeRTOS Object Handles
// ===============================================================

// Queue handle:
// Used to pass sensor_packet_t data from the producer task to the consumer task.
QueueHandle_t sensorQueue = NULL;

// Binary semaphore handle:
// Used to notify the event task when a special event occurs.
SemaphoreHandle_t eventSemaphore = NULL;

// Mutex handle:
// Used to protect Serial printing so multiple tasks do not print at the same time.
SemaphoreHandle_t serialMutex = NULL;

// Task handles:
// These let the monitor task inspect each task's stack usage.
TaskHandle_t producerTaskHandle = NULL;
TaskHandle_t consumerTaskHandle = NULL;
TaskHandle_t eventTaskHandle = NULL;
TaskHandle_t monitorTaskHandle = NULL;


// ===============================================================
// Thread-Safe Serial Printing
// ===============================================================

// Multiple FreeRTOS tasks can run and print messages.
// If they all use Serial.println() at the same time, output can become messy.
// This helper function uses a mutex so only one task prints at a time.
void safePrintln(const String &message)
{
    if (serialMutex != NULL) {
        xSemaphoreTake(serialMutex, portMAX_DELAY);
        Serial.println(message);
        xSemaphoreGive(serialMutex);
    }
}


// ===============================================================
// Task 1: Producer Task
// ===============================================================
//
// Purpose:
// - Creates fake sensor data
// - Sends the packet to the queue
// - Gives a semaphore every 5 packets
//
// Important functions used:
// - xQueueSend(): sends data into a queue
// - xSemaphoreGive(): signals another task
// - vTaskDelay(): lets other tasks run

void producerTask(void *parameter)
{
    (void)parameter;

    uint32_t counter = 0;

    while (1) {
        sensor_packet_t packet;

        packet.packet_id = counter;
        packet.temperature = 26.0f + (counter % 10);
        packet.timestamp_ms = millis();

        // Send the packet to the queue.
        // The queue stores a COPY of the packet, not the original variable.
        BaseType_t queueStatus = xQueueSend(
            sensorQueue,
            &packet,
            pdMS_TO_TICKS(100)
        );

        if (queueStatus == pdPASS) {
            safePrintln("[Producer] Sent packet ID: " + String(packet.packet_id));
        } else {
            safePrintln("[Producer] Queue full. Packet dropped.");
        }

        // Every 5 packets, signal the event task.
        // This demonstrates event-based synchronization.
        if ((counter > 0) && (counter % 5 == 0)) {
            xSemaphoreGive(eventSemaphore);
            safePrintln("[Producer] Gave event semaphore");
        }

        counter++;

        // Delay for 100 ms.
        // During this delay, the scheduler can run other tasks.
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}


// ===============================================================
// Task 2: Consumer Task
// ===============================================================
//
// Purpose:
// - Waits for packets from the queue
// - Prints the received packet data
//
// Important functions used:
// - xQueueReceive(): waits for data from the queue
// - portMAX_DELAY: block forever until data arrives

void consumerTask(void *parameter)
{
    (void)parameter;

    sensor_packet_t receivedPacket;

    while (1) {
        // Wait until a packet becomes available.
        // This task blocks here instead of wasting CPU time.
        BaseType_t queueStatus = xQueueReceive(
            sensorQueue,
            &receivedPacket,
            portMAX_DELAY
        );

        if (queueStatus == pdPASS) {
            safePrintln(
                "[Consumer] Received packet ID: " +
                String(receivedPacket.packet_id) +
                " | Temp: " +
                String(receivedPacket.temperature) +
                " C | Time: " +
                String(receivedPacket.timestamp_ms) +
                " ms"
            );
        }
    }
}


// ===============================================================
// Task 3: Event Task
// ===============================================================
//
// Purpose:
// - Waits for a binary semaphore
// - Runs only when the producer signals an event
//
// Important functions used:
// - xSemaphoreTake(): waits for the semaphore
// - xSemaphoreGive(): called by producer task to wake this task

void eventTask(void *parameter)
{
    (void)parameter;

    while (1) {
        // Wait here until the producer task gives the semaphore.
        // This task uses no CPU while it is blocked.
        BaseType_t semStatus = xSemaphoreTake(
            eventSemaphore,
            portMAX_DELAY
        );

        if (semStatus == pdPASS) {
            safePrintln("[Event] Semaphore received. Handling event...");
        }

        // Simulate event processing time.
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}


// ===============================================================
// Task 4: Monitor Task
// ===============================================================
//
// Purpose:
// - Prints stack high-water marks for each task
// - Helps check whether task stack sizes are too small
//
// High-water mark meaning:
// - It shows the minimum unused stack space remaining since the task started.
// - A very low number means the task may need a larger stack.

void monitorTask(void *parameter)
{
    (void)parameter;

    while (1) {
        safePrintln("------------ Task Monitor ------------");

        safePrintln(
            "[Monitor] Producer stack remaining: " +
            String(uxTaskGetStackHighWaterMark(producerTaskHandle))
        );

        safePrintln(
            "[Monitor] Consumer stack remaining: " +
            String(uxTaskGetStackHighWaterMark(consumerTaskHandle))
        );

        safePrintln(
            "[Monitor] Event task stack remaining: " +
            String(uxTaskGetStackHighWaterMark(eventTaskHandle))
        );

        safePrintln(
            "[Monitor] Monitor task stack remaining: " +
            String(uxTaskGetStackHighWaterMark(monitorTaskHandle))
        );

        safePrintln("--------------------------------------");

        // Monitor only needs to run occasionally.
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}


// ===============================================================
// Arduino Setup
// ===============================================================
//
// setup() runs once.
// This is where RTOS objects are created before the tasks begin running.

void setup()
{
    Serial.begin(115200);
    delay(1000);

    Serial.println();
    Serial.println("ESP32 FreeRTOS Task Lab Starting...");

    // -----------------------------------------------------------
    // Create Queue
    // -----------------------------------------------------------
    //
    // This queue can hold 5 sensor_packet_t items.
    // Producer task writes to it.
    // Consumer task reads from it.

    sensorQueue = xQueueCreate(
        5,
        sizeof(sensor_packet_t)
    );

    if (sensorQueue == NULL) {
        Serial.println("Failed to create sensor queue");
        while (1);
    }

    // -----------------------------------------------------------
    // Create Binary Semaphore
    // -----------------------------------------------------------
    //
    // Binary semaphore acts like a signal.
    // It is either available or not available.
    // Producer gives it.
    // Event task waits for it.

    eventSemaphore = xSemaphoreCreateBinary();

    if (eventSemaphore == NULL) {
        Serial.println("Failed to create event semaphore");
        while (1);
    }

    // -----------------------------------------------------------
    // Create Mutex
    // -----------------------------------------------------------
    //
    // Mutex protects shared resources.
    // Here, Serial is the shared resource.

    serialMutex = xSemaphoreCreateMutex();

    if (serialMutex == NULL) {
        Serial.println("Failed to create serial mutex");
        while (1);
    }

    // -----------------------------------------------------------
    // Create Tasks
    // -----------------------------------------------------------
    //
    // xTaskCreatePinnedToCore parameters:
    //
    // 1. Task function
    // 2. Task name
    // 3. Stack size in bytes
    // 4. Parameter passed into the task
    // 5. Priority
    // 6. Task handle
    // 7. ESP32 core number
    //
    // Higher priority number means higher priority.

    BaseType_t taskStatus;

    taskStatus = xTaskCreatePinnedToCore(
        producerTask,
        "Producer Task",
        4096,
        NULL,
        2,
        &producerTaskHandle,
        1
    );

    if (taskStatus != pdPASS) {
        Serial.println("Failed to create Producer Task");
        while (1);
    }

    taskStatus = xTaskCreatePinnedToCore(
        consumerTask,
        "Consumer Task",
        4096,
        NULL,
        2,
        &consumerTaskHandle,
        1
    );

    if (taskStatus != pdPASS) {
        Serial.println("Failed to create Consumer Task");
        while (1);
    }

    taskStatus = xTaskCreatePinnedToCore(
        eventTask,
        "Event Task",
        4096,
        NULL,
        1,
        &eventTaskHandle,
        1
    );

    if (taskStatus != pdPASS) {
        Serial.println("Failed to create Event Task");
        while (1);
    }

    taskStatus = xTaskCreatePinnedToCore(
        monitorTask,
        "Monitor Task",
        4096,
        NULL,
        1,
        &monitorTaskHandle,
        1
    );

    if (taskStatus != pdPASS) {
        Serial.println("Failed to create Monitor Task");
        while (1);
    }

    safePrintln("All tasks created successfully.");
}


// ===============================================================
// Arduino Loop
// ===============================================================
//
// loop() is left mostly empty because FreeRTOS tasks do the real work.
// The delay prevents the Arduino loop task from wasting CPU time.

void loop()
{
    vTaskDelay(pdMS_TO_TICKS(1000));
}