# Sistema IoT simulado: monitoreo de una planta con ESP32 y ThingSpeak

Trabajo práctico de IoT desarrollado íntegramente en simulación (Wokwi + ThingSpeak), sin hardware físico.

- **Simulación en Wokwi:** https://wokwi.com/projects/483702740924370945
- **Canal de ThingSpeak:** https://thingspeak.mathworks.com/channels/3623608

---

## 1. Objetivo

Monitorear las condiciones de una planta de interior (temperatura, humedad y luminosidad), enviar las mediciones a la nube (ThingSpeak) para verlas en gráficos y avisar con LEDs, de forma automática, cuando algún valor cruza un límite:

- **LED azul:** la humedad supera el 30 %.
- **LED amarillo:** la temperatura supera los 28 °C.
- **LED rojo (alerta):** alguna medición está fuera del rango adecuado para la planta.

## 2. Componentes utilizados

| Componente | Función | Pin ESP32 |
|---|---|---|
| ESP32 DevKit C v4 | Microcontrolador con WiFi | — |
| DHT22 | Sensor de temperatura y humedad | GPIO 13 (SDA) |
| Módulo fotorresistor (LDR) | Sensor de luminosidad (salida analógica AO) | GPIO 34 |
| LED azul + resistencia 220 Ω | Actuador: aviso de humedad | GPIO 18 |
| LED amarillo + resistencia 220 Ω | Actuador: aviso de temperatura | GPIO 4 |
| LED rojo + resistencia 220 Ω | Actuador: alerta de la planta | GPIO 21 |

Alimentación: DHT22 y LDR a 3V3; los cátodos de los tres LEDs y las masas de los sensores a GND.

## 3. Funcionamiento general

1. Al iniciar, el ESP32 se conecta a la red WiFi simulada de Wokwi (`Wokwi-GUEST`).
2. **Cada 2 segundos** lee el DHT22 (temperatura y humedad) y el LDR (convierte la lectura analógica de 12 bits a lux aproximados).
3. Con esos valores evalúa las condiciones lógicas y enciende o apaga cada LED.
4. **Cada 30 segundos** envía las tres mediciones a ThingSpeak con una petición HTTP GET a la API `update`.
5. Todo se muestra también en el monitor serie, por ejemplo:
   `T: 24.0 °C | H: 55.0 % | Luz: 499.6 lux | Azul: ON | Amarillo: OFF | Rojo: OFF`

Los tiempos se manejan con `millis()`: el `loop()` no usa `delay()`, por lo que el programa sigue leyendo sensores y controlando los LEDs mientras espera el próximo envío. Si se cae el WiFi, el `loop()` reintenta la conexión cada 10 s sin bloquearse.

## 4. Condiciones de activación de los actuadores

| LED | Se enciende cuando… |
|---|---|
| Azul (humedad) | Humedad > 30 % |
| Amarillo (temperatura) | Temperatura > 28 °C |
| Rojo (alerta) | Alguna medición sale del rango adecuado para una planta de interior (tabla siguiente) |

Rango adecuado elegido para la planta:

| Variable | Mínimo | Máximo | Motivo |
|---|---|---|---|
| Temperatura | 15 °C | 30 °C | Con menos frío la planta se frena; con más calor se estresa |
| Humedad | 40 % | 80 % | Con aire muy seco se secan las hojas; con mucha humedad aparecen hongos |
| Luminosidad | 200 lux | 50 000 lux | Con menos le falta luz; con más es sol directo muy fuerte |

Ejemplos: con 24 °C, 55 % y 500 lux sólo queda prendido el LED azul; a 29 °C se suma el amarillo; a 32 °C, con humedad del 25 % o con 100 lux se prende el rojo.

Los límites se pueden cambiar en las constantes `HUMEDAD_LED_AZUL`, `TEMP_LED_AMARILLO`, `TEMP_MIN`, `TEMP_MAX`, `HUM_MIN`, `HUM_MAX`, `LUX_MIN` y `LUX_MAX` de `sketch.ino`.

## 5. Configuración de ThingSpeak

1. Crear una cuenta en [thingspeak.mathworks.com](https://thingspeak.mathworks.com) y luego **Channels → My Channels → New Channel**.
2. Activar y nombrar los campos:

   | Campo | Nombre | Unidad |
   |---|---|---|
   | Field 1 | Temperatura | °C |
   | Field 2 | Humedad | % |
   | Field 3 | Luminosidad | lux |

3. Guardar el canal. ThingSpeak crea automáticamente un gráfico por campo (3 gráficos) en **Private View**; para compartirlos, en **Sharing** elegir *Share channel view with everyone* y revisar la **Public View**.
4. En **API Keys** copiar la **Write API Key** y ponerla en `secrets.h` (ver abajo).

> La cuenta gratuita acepta un dato cada 15 s como máximo; el proyecto envía cada 30 s.

El canal ya tiene datos enviados desde la simulación, incluidos casos de calor, aire seco y poca luz en los que se enciende el LED rojo.

## 6. Credenciales (no se publican)

Las credenciales están en `secrets.h`, que figura en `.gitignore` y **no se sube** al repositorio. En el repo sólo está la plantilla `secrets.example.h`:

```cpp
#define WIFI_SSID          "Wokwi-GUEST"
#define WIFI_PASSWORD      ""
#define THINGSPEAK_API_KEY "TU_WRITE_API_KEY"
```

## 7. Cómo ejecutar la simulación

### Opción A: abrir el proyecto ya armado

1. Abrir el link de Wokwi de arriba.
2. En la pestaña `secrets.h`, reemplazar `PEGAR_AQUI_TU_WRITE_API_KEY` por la Write API Key del canal (el proyecto público no la incluye a propósito).
3. Presionar ▶ y mover los sensores como se explica en el punto 6 de la opción B.

### Opción B: armarlo desde cero en wokwi.com

1. Entrar a [wokwi.com](https://wokwi.com) → **New Project → ESP32** (Arduino).
2. Reemplazar el contenido de `sketch.ino` y `diagram.json` por los de este repositorio.
3. Crear la pestaña `libraries.txt` (o agregar desde el **Library Manager** la biblioteca *DHT sensor library for ESPx*).
4. Con la flecha del administrador de archivos elegir **New file…**, llamarlo `secrets.h` y pegar el contenido de `secrets.example.h` con la Write API Key propia.
5. Presionar ▶ **Start the simulation**. En el monitor serie debe aparecer la IP y, cada 30 s, `ThingSpeak OK, entrada #N`.
6. Para probar los LEDs, mientras corre la simulación hacer clic sobre el **DHT22** (mover temperatura y humedad) y sobre el **LDR** (mover la luminosidad).

### Opción C: VS Code + extensión Wokwi

Compilar con PlatformIO o Arduino CLI y agregar un `wokwi.toml` que apunte al `.bin`/`.elf` generado; el `diagram.json` es el mismo.

## 8. Estructura del repositorio

```
├── sketch.ino           # Código fuente (Arduino/C++)
├── diagram.json         # Circuito de Wokwi
├── libraries.txt        # Dependencias (DHT sensor library for ESPx)
├── secrets.example.h    # Plantilla de credenciales (la real, secrets.h, está ignorada)
├── .gitignore
└── README.md
```
