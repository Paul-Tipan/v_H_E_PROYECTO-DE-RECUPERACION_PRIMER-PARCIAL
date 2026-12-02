# Control y monitoreo de un motor DC con Arduino e INA219

**Universidad Politécnica Salesiana — Sede Quito · Ingeniería Automotriz**
Vehículos Híbridos y Eléctricos · Proyecto de recuperación, primer parcial
Autor: Jhoel Mauricio Osorio Fonseca · Diciembre 2026

## Video del proyecto

[![Video explicativo del banco PWM + INA219](https://img.youtube.com/vi/UVhyaL3bGPc/hqdefault.jpg)](https://youtu.be/UVhyaL3bGPc)

▶️ **Ver en YouTube:** https://youtu.be/UVhyaL3bGPc

## ¿Qué hace el proyecto?

Un potenciómetro ajusta el ciclo de trabajo PWM que el Arduino Uno envía al puente H L298N para variar la velocidad de un motor DC de 12 V. Un sensor INA219, en serie con el positivo, mide el voltaje y la corriente que entran al puente. Con esas lecturas, el Arduino calcula la potencia (W) y la energía (Wh), y las muestra en una pantalla OLED y por el puerto serie en formato CSV.

## Componentes

| Componente | Función |
|---|---|
| Arduino Uno R3 | Lee la perilla, genera el PWM y calcula P y E |
| Módulo L298N | Entrega la energía al motor según el PWM |
| Sensor INA219 (shunt 0,1 Ω) | Mide voltaje y corriente de la rama de 12 V |
| OLED SSD1306 0,96" | Muestra PWM, Vmot, V, I, P y E en vivo |
| Potenciómetro 10 kΩ | Perilla de mando |
| Motor DC con reductora | Carga del sistema |
| Fuente 12 V + fusible + interruptor | Alimentación y protección |

## Conexiones principales

| Arduino | Destino |
|---|---|
| A0 | Cursor del potenciómetro |
| A2 / A3 | SDA / SCL del INA219 |
| A4 / A5 | SDA / SCL de la OLED |
| D9 | ENA del L298N (PWM) |
| D7 / D8 | IN1 / IN2 del L298N |
| 5V / GND | Alimentación de módulos y tierra común |

## Resultados observados

| PWM | Vmot | Corriente | Potencia |
|---|---|---|---|
| 0 % | 0 V | 0,045 A | 0,55 W |
| 51 % | 5,3 V | 0,160 A | 1,95 W |
| 82 % | 8,5 V | 0,167 A | 2,04 W |

A mayor PWM, mayor voltaje promedio en el motor y mayor velocidad. Sin carga mecánica, la potencia se estabiliza cerca de 2 W.

## Aplicación automotriz

El mismo principio controla el electroventilador del radiador: la ECU lo gobierna por PWM según la temperatura del refrigerante, y medir su corriente permite detectar fallas como un ventilador trabado o con escobillas gastadas.

## Contenido del repositorio

- `codigo/` — Programa de Arduino (versión 5)
- `diagrama/` — Esquema eléctrico
- `informe/` — Informe técnico en formato APA
- `fotos/` — Fotografías del montaje
- `datos/` — Registros CSV de los ensayos
