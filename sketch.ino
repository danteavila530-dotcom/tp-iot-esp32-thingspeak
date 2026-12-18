/*
 * ============================================================================
 *  Sistema IoT simulado - Monitoreo de una planta con ESP32 + ThingSpeak
 * ============================================================================
 *  Sensores:
 *    - DHT22 -> temperatura (°C) y humedad relativa (%)        [GPIO 13]
 *    - LDR   -> luminosidad (lux, aproximada)                   [GPIO 34]
 *  Actuadores (LEDs):
 *    - LED azul     -> se enciende si la humedad supera el 30 %       [GPIO 18]
 *    - LED amarillo -> se enciende si la temperatura supera los 28 °C [GPIO 4]
 *    - LED rojo     -> alerta: alguna medición está fuera del rango
 *                      adecuado para una planta de interior           [GPIO 21]
 *  Conectividad:
 *    - WiFi simulado de Wokwi ("Wokwi-GUEST")
 *    - Envío a ThingSpeak cada 30 s:
 *        field1 = temperatura, field2 = humedad, field3 = luminosidad
 *
 *  En todo el loop() se usa millis() en lugar de delay(), así el programa
 *  nunca queda "congelado" esperando.
 * ============================================================================
 */

#include <WiFi.h>
#include <HTTPClient.h>
#include "DHTesp.h"
#include "secrets.h"   // WIFI_SSID, WIFI_PASSWORD, THINGSPEAK_API_KEY (no se sube a GitHub)

// ---------------------------------------------------------------------------
// Pines
// ---------------------------------------------------------------------------
const int PIN_DHT          = 13;  // Datos del DHT22
const int PIN_LDR          = 34;  // Salida analógica (AO) del módulo LDR (ADC1)
const int PIN_LED_AZUL     = 18;  // LED azul: humedad
const int PIN_LED_AMARILLO = 4;   // LED amarillo: temperatura
const int PIN_LED_ROJO     = 21;  // LED rojo: alerta de la planta

// ---------------------------------------------------------------------------
// Intervalos de tiempo (en milisegundos) gestionados con millis()
// ---------------------------------------------------------------------------
const unsigned long INTERVALO_LECTURA = 2000UL;   // DHT22 admite 1 lectura cada 2 s
const unsigned long INTERVALO_ENVIO   = 30000UL;  // ThingSpeak: cada 30 s
const unsigned long INTERVALO_WIFI    = 10000UL;  // Reintento de conexión WiFi

unsigned long ultimaLectura = 0;
unsigned long ultimoEnvio   = 0;
unsigned long ultimoIntentoWifi = 0;
bool primerEnvioHecho = false;

// ---------------------------------------------------------------------------
// Condiciones de activación de los LEDs
// ---------------------------------------------------------------------------
const float HUMEDAD_LED_AZUL  = 30.0;  // %  -> LED azul si la humedad es mayor a 30 %
const float TEMP_LED_AMARILLO = 28.0;  // °C -> LED amarillo si la temperatura es mayor a 28 °C

// Rango adecuado para una planta de interior: fuera de él se enciende el LED rojo
const float TEMP_MIN = 15.0;     // °C
const float TEMP_MAX = 30.0;     // °C
const float HUM_MIN  = 40.0;     // %
const float HUM_MAX  = 80.0;     // %
const float LUX_MIN  = 200.0;    // lux (menos: le falta luz)
const float LUX_MAX  = 50000.0;  // lux (más: sol directo muy fuerte)

// ---------------------------------------------------------------------------
// Constantes del LDR de Wokwi para convertir la lectura analógica en lux
// ---------------------------------------------------------------------------
const float GAMMA = 0.7;
const float RL10  = 50;       // Resistencia del LDR a 10 lux (kΩ)

// ---------------------------------------------------------------------------
// Estado global
// ---------------------------------------------------------------------------
DHTesp dht;
float temperatura = NAN;
float humedad     = NAN;
float lux         = NAN;
bool  ledAzul     = false;
bool  ledAmarillo = false;
bool  ledRojo     = false;

// ============================================================================
//  Funciones auxiliares
// ============================================================================

// Conecta al WiFi. Se llama una vez en setup() (donde sí se permite esperar).
void conectarWiFi() {
  Serial.print("Conectando a WiFi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD, 6);   // Canal 6 acelera la conexión en Wokwi
  unsigned long inicio = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - inicio < 15000UL) {
    delay(250);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("\nWiFi conectado. IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\nNo se pudo conectar. Se reintentará desde el loop().");
  }
}

// Revisa la conexión sin bloquear: si se cayó, reintenta cada INTERVALO_WIFI.
void verificarWiFi(unsigned long ahora) {
  if (WiFi.status() == WL_CONNECTED) return;
  if (ahora - ultimoIntentoWifi >= INTERVALO_WIFI) {
    ultimoIntentoWifi = ahora;
    Serial.println("WiFi desconectado, reintentando...");
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD, 6);
  }
}

// Convierte la lectura del ADC (0-4095) del LDR en lux aproximados.
float leerLux() {
  int valorAnalogico = analogRead(PIN_LDR);
  float voltaje = valorAnalogico / 4095.0 * 3.3;
  if (voltaje >= 3.29) return 0.0;            // Oscuridad total: evita dividir por cero
  if (voltaje <= 0.0)  return 100000.0;        // Luz máxima
  float resistencia = 10000.0 * voltaje / (3.3 - voltaje);  // Divisor con resistencia fija de 10 kΩ
  return pow(RL10 * 1e3 * pow(10, GAMMA) / resistencia, 1.0 / GAMMA);
}

// Lee los dos sensores y guarda los valores en las variables globales.
void leerSensores() {
  TempAndHumidity datos = dht.getTempAndHumidity();
  if (dht.getStatus() == DHTesp::ERROR_NONE) {
    temperatura = datos.temperature;
    humedad     = datos.humidity;
  } else {
    Serial.print("Error DHT22: ");
    Serial.println(dht.getStatusString());
  }
  lux = leerLux();
}

// Lógica de control automático de los tres LEDs.
void controlarLeds() {
  // LED azul: humedad mayor a 30 %
  ledAzul = !isnan(humedad) && humedad > HUMEDAD_LED_AZUL;

  // LED amarillo: temperatura mayor a 28 °C
  ledAmarillo = !isnan(temperatura) && temperatura > TEMP_LED_AMARILLO;

  // LED rojo: alguna medición fuera del rango adecuado para la planta
  bool tempFuera = !isnan(temperatura) && (temperatura < TEMP_MIN || temperatura > TEMP_MAX);
  bool humFuera  = !isnan(humedad)     && (humedad < HUM_MIN || humedad > HUM_MAX);
  bool luzFuera  = !isnan(lux)         && (lux < LUX_MIN || lux > LUX_MAX);
  ledRojo = tempFuera || humFuera || luzFuera;

  digitalWrite(PIN_LED_AZUL,     ledAzul     ? HIGH : LOW);
  digitalWrite(PIN_LED_AMARILLO, ledAmarillo ? HIGH : LOW);
  digitalWrite(PIN_LED_ROJO,     ledRojo     ? HIGH : LOW);
}

// Muestra las mediciones y el estado de los LEDs en el monitor serie.
void imprimirEstado() {
  Serial.printf("T: %.1f °C | H: %.1f %% | Luz: %.1f lux | Azul: %s | Amarillo: %s | Rojo: %s\n",
                temperatura, humedad, lux,
                ledAzul     ? "ON" : "OFF",
                ledAmarillo ? "ON" : "OFF",
                ledRojo     ? "ON" : "OFF");
}

// Envía las tres mediciones a ThingSpeak mediante una petición HTTP GET.
void enviarThingSpeak() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Sin WiFi: envío a ThingSpeak omitido.");
    return;
  }

  // Armado de la URL: field1 = temperatura, field2 = humedad, field3 = luminosidad
  String url = "http://api.thingspeak.com/update?api_key=";
  url += THINGSPEAK_API_KEY;
  if (!isnan(temperatura)) url += "&field1=" + String(temperatura, 1);
  if (!isnan(humedad))     url += "&field2=" + String(humedad, 1);
  if (!isnan(lux))         url += "&field3=" + String(lux, 1);

  HTTPClient http;
  http.begin(url);
  int codigo = http.GET();
  if (codigo == 200) {
    String respuesta = http.getString();   // ThingSpeak devuelve el nº de entrada (0 = error)
    if (respuesta.toInt() > 0) {
      Serial.println("ThingSpeak OK, entrada #" + respuesta);
    } else {
      Serial.println("ThingSpeak rechazó el dato (revisar API Key o límite de 15 s).");
    }
  } else {
    Serial.printf("Error HTTP al enviar: %d\n", codigo);
  }
  http.end();
}

// ============================================================================
//  setup(): se ejecuta una sola vez
// ============================================================================
void setup() {
  Serial.begin(115200);

  pinMode(PIN_LED_AZUL, OUTPUT);
  pinMode(PIN_LED_AMARILLO, OUTPUT);
  pinMode(PIN_LED_ROJO, OUTPUT);
  digitalWrite(PIN_LED_AZUL, LOW);
  digitalWrite(PIN_LED_AMARILLO, LOW);
  digitalWrite(PIN_LED_ROJO, LOW);

  analogReadResolution(12);              // ADC de 12 bits (0-4095)
  dht.setup(PIN_DHT, DHTesp::DHT22);

  conectarWiFi();
}

// ============================================================================
//  loop(): sin delay(), todo se temporiza con millis()
// ============================================================================
void loop() {
  unsigned long ahora = millis();

  verificarWiFi(ahora);

  // 1) Lectura periódica de sensores + control de los LEDs (cada 2 s)
  if (ahora - ultimaLectura >= INTERVALO_LECTURA) {
    ultimaLectura = ahora;
    leerSensores();
    controlarLeds();
    imprimirEstado();
  }

  // 2) Envío a ThingSpeak (primer envío apenas hay datos, luego cada 30 s)
  bool hayDatos = !isnan(temperatura) || !isnan(lux);
  if (hayDatos && (!primerEnvioHecho || ahora - ultimoEnvio >= INTERVALO_ENVIO)) {
    ultimoEnvio = ahora;
    primerEnvioHecho = true;
    enviarThingSpeak();
  }
}
