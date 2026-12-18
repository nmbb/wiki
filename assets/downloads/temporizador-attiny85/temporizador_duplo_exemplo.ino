// Exemplo didáctico com dois LEDs, não o firmware de 2018.
// ATtiny85 com core Arduino: verificar a numeração de D0 e D1.
const byte etapa1 = 0;
const byte etapa2 = 1;

// Tempos escolhidos apenas para demonstrar a sequência.
const unsigned long atraso1 = 2000UL;
const unsigned long atraso2 = 30000UL;

void setup() {
  digitalWrite(etapa1, LOW);
  digitalWrite(etapa2, LOW);
  pinMode(etapa1, OUTPUT);
  pinMode(etapa2, OUTPUT);

  delay(atraso1);
  digitalWrite(etapa1, HIGH);

  delay(atraso2);
  digitalWrite(etapa2, HIGH);
}

void loop() {
  // A sequência ocorre apenas uma vez, no arranque.
}
