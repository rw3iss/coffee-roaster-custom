/*
  SD card read/write

  This example shows how to read and write data to and from an SD card file
  The circuit:
   SD card attached to SPI bus as follows:
 ** MOSI - pin 11
 ** MISO - pin 12
 ** CLK - pin 13
 ** CS - pin 4 (for MKRZero SD: SDCARD_SS_PIN)

  created   Nov 2010
  by David A. Mellis
  modified 9 Apr 2012
  by Tom Igoe

  This example code is in the public domain.

*/
#pragma once

#include <ArduinoJson.h>
#include <SD.h>
#include <SPI.h>

#include <string>
using namespace std;

class SDCard {
    public:
        SDCard(int pin_sd_cs) {
            if (!SD.begin(pin_sd_cs)) {  // CS pin
                Serial.println("SD initialization failed!");
            }
        };

        ~SDCard(){};

        void test();
        JsonObject readFile(const char *filename);
        void writeFile(const char *filename, const char *text);
        void printFile(const char *filename);

    private:
        File myFile;
};

JsonObject SDCard::readFile(const char *filename) {
    File file = SD.open(filename);
    JsonObject object;

    StaticJsonDocument<512> doc;
    DeserializationError error = deserializeJson(doc, file);

    if (error) {
        debug("Failed to read file, using default configuration");
    } else {
        object = doc.to<JsonObject>();
    }

    file.close();
    return object;
};

void SDCard::writeFile(const char *filename, const char *text) {
    debug("writeFile:");
    debug(filename);
    debug(text);

    File f = SD.open(filename, FILE_WRITE);
    if (f) {
        f.println(text);
        f.close();
    } else {
        debug("error opening file");
    }
};

void SDCard::printFile(const char *filename) {
    File f = SD.open(filename, FILE_WRITE);
    if (f) {
        while (f.available()) {
            Serial.print((char)f.read());
        }
        f.close();
    } else {
        debug("error opening file for printFile");
    }
};

void SDCard::test() {
    debug("Testing SD Card");
    myFile = SD.open("test.txt", FILE_WRITE);

    // if the file opened okay, write to it:
    if (myFile) {
        Serial.print("Writing to test.txt...");
        myFile.println("testing 1, 2, 3.");
        // close the file:
        myFile.close();
        Serial.println("done.");
    } else {
        // if the file didn't open, print an error:
        Serial.println("error opening test.txt");
    }

    // re-open the file for reading:
    myFile = SD.open("test.txt");
    if (myFile) {
        Serial.println("test.txt:");

        // read from the file until there's nothing else in it:
        while (myFile.available()) {
            Serial.write(myFile.read());
        }
        // close the file:
        myFile.close();
    } else {
        // if the file didn't open, print an error:
        Serial.println("error opening test.txt");
    }
}
