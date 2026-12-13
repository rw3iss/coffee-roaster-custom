struct AppState {
    int programOn; // program is running (automated mode)

    int motorOn;
    int motorSpeed; // not used atm

    int heaterEnabled;
    int heaterOn;

    int targetTemp;
    float currentTemp;

    int exhaustOn;
    int ejectOn;
    int coolingOn;

    unsigned long roastStartedAt;
    unsigned long roastSeconds;
    unsigned long roastEjectedAt;
};