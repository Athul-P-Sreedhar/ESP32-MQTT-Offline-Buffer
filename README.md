# ESP32-MQTT-Offline-Buffer

## UpStartInterns - Embedded Systems & IoT
### Task 03: Network Connected Device


An ESP32 reads temperature and humidity from a DHT22 and publishes them over MQTT. It reconnects on its own and keeps readings while offline. Built for the Wokwi simulator.


## How to run

1. Create a new ESP32 project on https://wokwi.com.
2. Copy in `sketch.ino`, `diagram.json` and `libraries.txt`.
3. Change `TOPIC` in `sketch.ino` to something unique.
4. Start the simulation and open the Serial Monitor.
5. Open https://www.hivemq.com/demos/websocket-client/, connect, and subscribe to the same topic.

## LED status

| LED | Meaning |
|---|---|
| Solid | Wi-Fi and MQTT connected |
| Slow blink | Wi-Fi connected, MQTT not connected |
| Fast blink | No Wi-Fi |

## Testing reconnect and buffering

1. Wait until the LED is solid and messages appear in HiveMQ.
2. Press the red button. This simulates a network outage.
3. Wait about 30 seconds. The `buffered=` count rises.
4. Press the button again. The device reconnects and sends the stored readings, oldest first.
5. Check that the `seq` numbers in HiveMQ have no gaps.

## Design decisions

- **Ring buffer of 50 readings.** At one reading every 5 s this covers about 4 minutes. When full, the oldest reading is dropped.
- **Delivery check.** PubSubClient publishes at QoS 0, so a successful publish does not prove arrival. The device subscribes to its own topic and removes a reading only after the broker sends it back.
- **Timed retries.** Wi-Fi and MQTT retries are scheduled with `millis()`. An MQTT connection attempt can still pause the loop for a few seconds.

## Limitations

- A reading may be delivered twice. Use `boot` and `seq` to remove duplicates.
- The buffer is in RAM, so it is lost on reset.
- The outage is simulated with a button.
- The public broker has no authentication or encryption.

