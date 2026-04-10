Title: Statistical Detection of Rogue Nodes in ESP-NOW Based IoT Sensor Networks

Overview:

This project presents a secure IoT architecture that detects spoofed or malicious sensor nodes in a wireless network. Unlike traditional systems that rely only on encryption, this system verifies the physical behavior of sensor data to identify fake nodes.

The system is implemented using ESP32 devices communicating via ESP-NOW, with real-time data processing and visualization.

Problem Statement:

In IoT networks, attackers can clone or spoof sensor nodes and send realistic but false data, which bypasses traditional encryption-based security.

This project addresses:

How to verify whether a sensor node is physically genuine, not just digitally authenticated?

Proposed Solution:

We introduce a trust-based detection mechanism that analyzes sensor behavior using statistical features.

The system:

Collects real-time sensor data. 
Extracts features like:
Standard Deviation,
Temperature-Humidity Correlation,
Computes a Suspicion Score.
Classifies nodes as:
    Legitimate or
    Fake
    
System Architecture:

Real Sensor Node (ESP32 + DHT22) → sends actual data,
Fake Node (ESP32 Attacker) → sends manipulated data,
ESP-NOW Communication Layer → wireless transmission,
Gateway Node (ESP32) → processes data,
Detection Engine → evaluates trust,
Dashboard → real-time visualization.

Technologies Used:

ESP32 (WiFi + ESP-NOW),
Arduino IDE,
DHT22 Sensor,
Web Dashboard (for visualization),
Serial Communication.

Features:

Real-time IoT monitoring,
Fake node detection,
Behaviour-based authentication,
Lightweight (no heavy ML required),
Works without cloud dependency.

Results:

Successfully detected fake nodes with high suspicion score.
Real nodes maintained stable statistical patterns.
System works in real-time with minimal latency.

Demo:

https://drive.google.com/file/d/1RWlnTSVYXwFcIl65wn6FtDzyRWkbEWn8/view?usp=sharing

Future Improvements:

Add encryption layer (AES + trust combined),
Multi-node consensus detection,
RSSI-based location verification,
Cloud integration.
