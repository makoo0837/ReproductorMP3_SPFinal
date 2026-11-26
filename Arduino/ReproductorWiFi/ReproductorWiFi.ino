#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Adafruit_GFX.h>
#include <Adafruit_GC9A01A.h>
#include <TJpg_Decoder.h>
#include <FS.h>
#include <LittleFS.h>
#include <DFRobotDFPlayerMini.h>

// ---------- WiFi (cámbialo por tu red; el ESP32 solo usa redes de 2.4 GHz) ----------
const char* WIFI_SSID     = "NOMBRE_DE_TU_RED";
const char* WIFI_PASSWORD = "CONTRASEÑA_DE_TU_RED";
const char* NOMBRE_MDNS   = "reproductor";   // quedará como http://reproductor.local

// Pantalla (SPI por hardware: SCK = GPIO18, MOSI = GPIO23)
#define TFT_CS   5
#define TFT_DC   27
#define TFT_RST  33

// DFPlayer
const int PIN_RX = 16;   // RX2 del ESP32  <- TX del DFPlayer
const int PIN_TX = 17;   // TX2 del ESP32  -> RX del DFPlayer (con 1 kΩ)

const int VOLUMEN_MAX = 20;

// Nombres en el mismo orden que 0001.mp3, 0002.mp3...
const char* NOMBRES[] = {"Sector 17"};
const int TOTAL = sizeof(NOMBRES) / sizeof(NOMBRES[0]);

// Esta carátula ya trae texto, así que el nombre solo se dibuja si falta la imagen
const bool NOMBRE_SOBRE_IMAGEN = false;

Adafruit_GC9A01A tft(TFT_CS, TFT_DC, TFT_RST);
DFRobotDFPlayerMini player;
WebServer server(80);

int pista = 1;
int volumen = 8;
bool pausado = false;
bool detenido = false;
unsigned long ultimoFin = 0;

void textoCentrado(const char* texto, int y, int tam) {
  int16_t x1, y1;
  uint16_t w, h;
  tft.setTextSize(tam);
  tft.getTextBounds(texto, 0, 0, &x1, &y1, &w, &h);
  tft.setCursor(120 - w / 2, y);
  tft.print(texto);
}

// TJpg_Decoder entrega bloques de la imagen; aquí se dibujan en la pantalla
bool tft_output(int16_t x, int16_t y, uint16_t w, uint16_t h, uint16_t* bitmap) {
  if (y >= 240) return 0;
  tft.drawRGBBitmap(x, y, bitmap, w, h);
  return 1;
}

void dibujarPausa() {
  tft.fillCircle(120, 120, 28, GC9A01A_BLACK);
  tft.fillRect(108, 106, 9, 28, GC9A01A_WHITE);
  tft.fillRect(123, 106, 9, 28, GC9A01A_WHITE);
}

void dibujarStop() {
  tft.fillCircle(120, 120, 28, GC9A01A_BLACK);
  tft.fillRect(107, 107, 26, 26, GC9A01A_WHITE);
}

void mostrarPista() {
  String archivo = "/cover" + String(pista) + ".jpg";

  if (LittleFS.exists(archivo)) {
    TJpgDec.drawFsJpg(0, 0, archivo.c_str(), LittleFS);
    if (NOMBRE_SOBRE_IMAGEN) {
      tft.fillRoundRect(40, 196, 160, 26, 8, GC9A01A_BLACK);
      tft.setTextColor(GC9A01A_WHITE);
      textoCentrado(NOMBRES[pista - 1], 203, 2);
    }
  } else {                                       // sin imagen: disco sencillo con el nombre
    tft.fillScreen(GC9A01A_BLACK);
    tft.fillCircle(120, 120, 105, 0x4208);       // gris oscuro
    tft.fillCircle(120, 120, 38, 0xFD20);        // naranja
    tft.fillCircle(120, 120, 6, GC9A01A_BLACK);
    tft.setTextColor(GC9A01A_WHITE);
    textoCentrado(NOMBRES[pista - 1], 200, 2);
    Serial.println("No se encontro la imagen: " + archivo);
  }

  if (detenido) dibujarStop();
  else if (pausado) dibujarPausa();
}

// ---------- Acciones del reproductor (las usan el monitor serie y la WiFi) ----------
void reproducir(int n) {
  pista = (n < 1) ? TOTAL : (n > TOTAL ? 1 : n);
  pausado = false;
  detenido = false;
  player.play(pista);
  mostrarPista();
  Serial.printf("Pista %d: %s\n", pista, NOMBRES[pista - 1]);
}

void accionPlay() {
  if (detenido) {
    reproducir(pista);                  // tras un stop, empieza la pista desde el inicio
  } else if (pausado) {
    pausado = false;
    player.start();                     // continúa donde se quedó
    mostrarPista();
  }
}

void accionPausa() {
  if (detenido || pausado) return;
  pausado = true;
  player.pause();
  mostrarPista();
}

void accionStop() {
  if (detenido) return;
  detenido = true;
  pausado = false;
  player.stop();
  mostrarPista();
}

void cambiarVolumen(int delta) {
  volumen = constrain(volumen + delta, 0, VOLUMEN_MAX);
  player.volume(volumen);
  Serial.printf("Volumen: %d\n", volumen);
}

// ---------- Servidor web ----------
void enviarEstado() {
  String estado = detenido ? "detenido" : (pausado ? "pausado" : "reproduciendo");
  String nombre = NOMBRES[pista - 1];
  nombre.replace("\"", "\\\"");

  String json = "{";
  json += "\"estado\":\"" + estado + "\",";
  json += "\"pista\":" + String(pista) + ",";
  json += "\"total\":" + String(TOTAL) + ",";
  json += "\"nombre\":\"" + nombre + "\",";
  json += "\"volumen\":" + String(volumen) + ",";
  json += "\"volumenMax\":" + String(VOLUMEN_MAX);
  json += "}";

  server.sendHeader("Access-Control-Allow-Origin", "*");   // por si lo pruebas directo desde el navegador
  server.send(200, "application/json", json);
}

// Registra una ruta POST que ejecuta una acción y responde con el estado
void ruta(const char* uri, void (*accion)()) {
  server.on(uri, HTTP_POST, [accion]() {
    accion();
    enviarEstado();
  });
}

void iniciarServidor() {
  server.on("/estado", HTTP_GET, enviarEstado);
  ruta("/play",      accionPlay);
  ruta("/pausa",     accionPausa);
  ruta("/stop",      accionStop);
  ruta("/siguiente", []() { reproducir(pista + 1); });
  ruta("/anterior",  []() { reproducir(pista - 1); });
  ruta("/volumen/subir", []() { cambiarVolumen(+2); });
  ruta("/volumen/bajar", []() { cambiarVolumen(-2); });

  server.onNotFound([]() {
    server.sendHeader("Access-Control-Allow-Origin", "*");
    server.send(404, "application/json", "{\"error\":\"ruta no encontrada\"}");
  });
  server.begin();
}

void conectarWiFi() {
  tft.fillScreen(GC9A01A_BLACK);
  tft.setTextColor(GC9A01A_WHITE);
  textoCentrado("Conectando WiFi", 110, 2);

  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);                          // respuestas más rápidas
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long inicio = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - inicio < 15000) {
    delay(250);
    Serial.print(".");
  }
  Serial.println();

  tft.fillScreen(GC9A01A_BLACK);
  if (WiFi.status() == WL_CONNECTED) {
    String ip = WiFi.localIP().toString();
    Serial.println("WiFi OK, IP: " + ip);
    if (MDNS.begin(NOMBRE_MDNS)) {
      MDNS.addService("http", "tcp", 80);
      Serial.printf("Tambien disponible en http://%s.local\n", NOMBRE_MDNS);
    }
    textoCentrado("WiFi OK", 95, 2);
    textoCentrado(ip.c_str(), 125, 2);
    iniciarServidor();
  } else {
    Serial.println("No se pudo conectar a la WiFi (sigue funcionando por serie)");
    textoCentrado("Sin WiFi", 110, 2);
  }
  delay(2000);                                   // deja ver la IP en la pantalla
}

void setup() {
  Serial.begin(115200);

  tft.begin();
  tft.fillScreen(GC9A01A_BLACK);
  tft.setTextColor(GC9A01A_WHITE);
  textoCentrado("Iniciando...", 110, 2);

  if (!LittleFS.begin(true)) Serial.println("LittleFS no inicio");
  TJpgDec.setJpgScale(1);
  TJpgDec.setCallback(tft_output);
  // Si los colores salen raros, prueba: TJpgDec.setSwapBytes(true);

  Serial2.begin(9600, SERIAL_8N1, PIN_RX, PIN_TX);
  delay(3000);

  if (!player.begin(Serial2)) {                  // igual que en las pruebas que funcionaron
    Serial.println("DFPlayer no responde");
    tft.fillScreen(GC9A01A_RED);
    textoCentrado("DFPlayer ERROR", 110, 2);
    while (true) delay(1000);
  }
  Serial.println("DFPlayer OK");

  player.setTimeOut(500);
  player.outputDevice(DFPLAYER_DEVICE_SD);
  delay(300);
  player.volume(volumen);
  delay(300);

  conectarWiFi();

  Serial.println("Comandos: n=siguiente  b=anterior  p=pausa/continuar  s=stop  +/-=volumen");
  reproducir(1);
}

void loop() {
  server.handleClient();                         // atiende las peticiones de tu programa

  if (Serial.available()) {
    char c = Serial.read();
    if (c == 'n') reproducir(pista + 1);
    else if (c == 'b') reproducir(pista - 1);
    else if (c == 'p') { if (pausado || detenido) accionPlay(); else accionPausa(); }
    else if (c == 's') accionStop();
    else if (c == '+') cambiarVolumen(+2);
    else if (c == '-') cambiarVolumen(-2);
  }

  // Al terminar una pista pasa a la siguiente (con una sola canción, se repite)
  if (player.available()) {
    if (player.readType() == DFPlayerPlayFinished && !detenido && millis() - ultimoFin > 1500) {
      ultimoFin = millis();
      reproducir(pista + 1);
    }
  }
}
