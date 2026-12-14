// Teste da Ponte H (ESP32) com controle Xbox Series S via Bluetooth (BLE)
//
// Biblioteca necessária (Gerenciador de Bibliotecas da Arduino IDE):
//   - XboxSeriesXControllerESP32_asukiaaa
//
// Controles:
//   Joystick esquerdo para cima/baixo -> aceleração e ré
//   Joystick esquerdo para esquerda/direita -> direção
//   Botão B -> parada de emergência
//   Botão A -> ambos os motores à frente em velocidade fixa
//
// Se a direção de movimento ficar invertida, altere INVERTER_Y.
// Se o sentido das curvas ficar invertido, altere INVERTER_X.

#include <XboxSeriesXControllerESP32_asukiaaa.hpp>

XboxSeriesXControllerESP32_asukiaaa::Core xboxController;

// Canal A (Motor 1)
const int ENA = 13;  // Fio cinza
const int IN1 = 12;  // Fio roxo
const int IN2 = 14;  // Fio azul

// Canal B (Motor 2)
const int IN3 = 27;  // Fio verde
const int IN4 = 26;  // Fio amarelo
const int ENB = 25;  // Fio laranja

const bool INVERTER_Y = true;  // "Cima" normalmente retorna valor baixo
const bool INVERTER_X = false; // Mude para true se as curvas ficarem invertidas

const int ZONA_MORTA = 6000;       // Ignora pequenas variações perto do centro
const int CENTRO = 32768;          // Centro aproximado do eixo (0..65535)
const int PWM_MIN = 110;           // PWM mínimo para vencer a inércia dos motores
const unsigned long TIMEOUT_MS = 500;

unsigned long ultimoSinal = 0;

// Converte um eixo do joystick em velocidade de -255 a 255.
int lerEixo(uint16_t valor, bool inverter) {
  long delta = (long)valor - CENTRO;

  if (inverter) {
    delta = -delta;
  }

  int magnitude = abs(delta);

  if (magnitude < ZONA_MORTA) {
    return 0;
  }

  magnitude = constrain(magnitude, ZONA_MORTA, CENTRO);

  int velocidade = map(
    magnitude,
    ZONA_MORTA,
    CENTRO,
    PWM_MIN,
    255
  );

  velocidade = constrain(velocidade, PWM_MIN, 255);

  return (delta > 0) ? velocidade : -velocidade;
}

// Mistura aceleração e direção para controlar os dois motores.
// Aceleração positiva: frente. Aceleração negativa: ré.
// Direção positiva: curva para a direita.
void misturarMotores(int aceleracao, int direcao, int &motorA, int &motorB) {
  motorA = aceleracao + direcao;
  motorB = aceleracao - direcao;

  // Mantém a proporção entre os motores e limita o PWM a -255..255.
  int maior = max(abs(motorA), abs(motorB));

  if (maior > 255) {
    motorA = (long)motorA * 255 / maior;
    motorB = (long)motorB * 255 / maior;
  }
}

void moverMotor(int pinoEN, int pinoA, int pinoB, int velocidade) {
  velocidade = constrain(velocidade, -255, 255);

  if (velocidade > 0) {
    digitalWrite(pinoA, HIGH);
    digitalWrite(pinoB, LOW);
  } else if (velocidade < 0) {
    digitalWrite(pinoA, LOW);
    digitalWrite(pinoB, HIGH);
  } else {
    digitalWrite(pinoA, LOW);
    digitalWrite(pinoB, LOW);
  }

  analogWrite(pinoEN, abs(velocidade));
}

void pararMotores() {
  moverMotor(ENA, IN1, IN2, 0);
  moverMotor(ENB, IN3, IN4, 0);
}

void setup() {
  Serial.begin(115200);

  pinMode(ENA, OUTPUT);
  pinMode(IN1, OUTPUT);
  pinMode(IN2, OUTPUT);
  pinMode(IN3, OUTPUT);
  pinMode(IN4, OUTPUT);
  pinMode(ENB, OUTPUT);

  pararMotores();

  Serial.println("Procurando controle Xbox... coloque-o em modo de pareamento.");
  xboxController.begin();
}

void loop() {
  xboxController.onLoop();

  if (xboxController.isConnected()) {
    if (xboxController.isWaitingForFirstNotification()) {
      // Ainda não chegaram dados do controle: mantém os motores parados.
      pararMotores();
    } else {
      ultimoSinal = millis();

      // Botão B: parada de emergência.
      if (xboxController.xboxNotif.btnB) {
        pararMotores();
        Serial.println("PARADA (B)");
      }
      // Botão A: ambos os motores para a frente em velocidade fixa.
      else if (xboxController.xboxNotif.btnA) {
        moverMotor(ENA, IN1, IN2, 200);
        moverMotor(ENB, IN3, IN4, 200);
        Serial.println("A: ambos a frente (200)");
      }
      // Joystick esquerdo: eixo vertical acelera; eixo horizontal vira.
      else {
        int aceleracao = lerEixo(
          xboxController.xboxNotif.joyLVert,
          INVERTER_Y
        );

        int direcao = lerEixo(
          xboxController.xboxNotif.joyLHori,
          INVERTER_X
        );

        int velA;
        int velB;

        misturarMotores(aceleracao, direcao, velA, velB);

        moverMotor(ENA, IN1, IN2, velA);
        moverMotor(ENB, IN3, IN4, velB);

        static unsigned long ultimoPrint = 0;

        if (millis() - ultimoPrint > 200) {
          ultimoPrint = millis();
          Serial.printf("Motor 1: %4d | Motor 2: %4d\n", velA, velB);
        }
      }
    }
  } else {
    // Sem controle conectado: motores parados.
    pararMotores();

    if (xboxController.getCountFailedConnection() > 2) {
      Serial.println("Falha ao conectar, reiniciando...");
      ESP.restart();
    }
  }

  // Segurança: para os motores se deixar de receber dados.
  if (millis() - ultimoSinal > TIMEOUT_MS) {
    pararMotores();
  }

  delay(10);
}