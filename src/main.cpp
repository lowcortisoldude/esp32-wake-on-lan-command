/*
 * ESP32-Discord-WakeOnCommand v0.1
 * Copyright (C) 2023  Neo Ting Wei Terrence
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */

#include <Arduino.h>
#include <ArduinoJson.h>
#include <WiFiMulti.h>
#include <WiFiUdp.h>
#include <WiFiClientSecure.h>
#include <WakeOnLan.h>
#include <HTTPClient.h>
#include <ESP32Ping.h>
#include <UniversalTelegramBot.h>

#include <discord.h>
#include <interactions.h>
#include <privateconfig.h>
#include <Preferences.h>
#include "esp_task_wdt.h"
#include <BleGamepad.h>
Preferences preferences;

#define LOGIN_INTERVAL 30000 //Cannot be too short to give time to initially retrieve the gateway API

WiFiMulti wifiMulti;
WiFiUDP UDP;
WakeOnLan WOL(UDP);

Discord::Bot discord(botToken, applicationId);

bool botEnabled = true;
bool broadcastAddrSet = false;
bool commandsRegistered = false;
unsigned long lastLoginAttempt = 0;

unsigned long lastLoopAlive = 0;
#define STUCK_TIMEOUT 30000  // 30s

WiFiClientSecure secured_client;
UniversalTelegramBot telegramBot(telegramToken, secured_client);
bool telegramEnabled = false;
unsigned long lastTelegramMessageTime = 0;
const unsigned long TELEGRAM_TIMEOUT = 60000;

unsigned long lastCheckTime = 0;
const unsigned long botPollingInterval = 4000;
BleGamepadConfiguration bleConfig;
BleGamepad bleGamepad("Wireless Controller", "Sony Interactive Entertainment", 100);
bool gamepadStarted = false;

bool update_wifi_status()
{
    if (wifiMulti.run() == WL_CONNECTED) {
        if (broadcastAddrSet) return true;

        IPAddress broadcastAddr = WOL.calculateBroadcastAddress(WiFi.localIP(), WiFi.subnetMask());
        Serial.print("[WIFI] Broadcast address set to ");
        broadcastAddr.printTo(Serial);
        Serial.println();
        broadcastAddrSet = true;
        Serial.println("[WIFI] Wi-Fi connection established.");
        return true;
    }
    broadcastAddrSet = false;
    return false;
}

String getWANIP() {
    HTTPClient http;
    http.begin("http://api.ipify.org");
    int httpCode = http.GET();
    String payload = "Unknown";

    if (httpCode == 200) {
        payload = http.getString();
    } else {
        payload = "Error: " + String(httpCode);
    }
    http.end();
    return payload;
}

/* String checkStatus(const char* name, const char* ip) {
    static String msg;
    IPAddress target;
    if (!target.fromString(ip)) {
        msg = String("[ERROR] Invalid IP for ") + name;
        return msg;
    }

    if (Ping.ping(target, 1)) {
        msg = String(name) + " is ONLINE";
    } else {
        msg = String(name) + " is OFFLINE";
    }
    return msg;
} */
void pressHome() {
    if (!gamepadStarted) {
        Serial.println("[BLE] Gamepad not started yet.");
        return;
    }
    if (bleGamepad.isConnected()) {
        Serial.println("[BLE] Pressing Home...");
        bleGamepad.pressHome();
        delay(200);
        bleGamepad.releaseHome();
        Serial.println("[BLE] Home released.");
    } else {
        Serial.println("[BLE] Gamepad not connected to PS.");
    }
}
void pressX() {
    if (!gamepadStarted) {
        Serial.println("[BLE] Gamepad not started yet.");
        return;
    }
    if (bleGamepad.isConnected()) {
        Serial.println("[BLE] Pressing X...");
        bleGamepad.press(BUTTON_1);
        delay(200);
        bleGamepad.release(BUTTON_1);
        Serial.println("[BLE] X released.");
    } else {
        Serial.println("[BLE] Gamepad not connected to PS.");
    }
}
void on_discord_interaction(const char* name, const JsonObject& interaction) {
    Serial.println("[DISCORD] Interaction received.");

/*     if (strcmp(name, "ping") == 0) {
        Discord::Bot::MessageResponse response;
        response.content = String("Bot uplink online.");
        discord.sendCommandResponse(
            Discord::Bot::InteractionResponse::CHANNEL_MESSAGE_WITH_SOURCE,
            response
        );
    } */
    if (strcmp(name, "wanip") == 0) {
        Discord::Bot::MessageResponse response;
        String wanIP = getWANIP();  
        response.content = "Current WAN IP: " + wanIP;
        discord.sendCommandResponse(
            Discord::Bot::InteractionResponse::CHANNEL_MESSAGE_WITH_SOURCE,
            response
        );
    }
/*     else if (strcmp(name, "pcstatus") == 0) {
        Discord::Bot::MessageResponse response;
        response.content = checkStatus("PC", PCTargetIP);
        discord.sendCommandResponse(
            Discord::Bot::InteractionResponse::CHANNEL_MESSAGE_WITH_SOURCE,
            response
        );
    } */
    else if (strcmp(name, "reset") == 0) {
        Discord::Bot::MessageResponse response;
        uint64_t id;

        if (interaction.containsKey("member")) {
            id = interaction["member"]["user"]["id"];
        } else {
            id = interaction["user"]["id"];
        }

        bool authorised = false;
        for (int i = 0; i < sizeof(botOwnerIds) / sizeof(botOwnerIds[0]); ++i) {
            if (id == botOwnerIds[i]) {
                authorised = true;
                break;
            }
        }

        if (authorised) {
            response.content = "Bot is restarting now...";
            discord.sendCommandResponse(
                Discord::Bot::InteractionResponse::CHANNEL_MESSAGE_WITH_SOURCE,
                response
            );
            Serial.println("[DISCORD] Manual reset triggered.");
            delay(2000);
            ESP.restart();
        } else {
            response.content = "Access denied.";
            response.flags = Discord::Bot::MessageResponse::Flags::EPHEMERAL;
            discord.sendCommandResponse(
                Discord::Bot::InteractionResponse::CHANNEL_MESSAGE_WITH_SOURCE,
                response
            );
        }

    }
            else if (strcmp(name, "home") == 0) {
        Discord::Bot::MessageResponse response;
        uint64_t id;
        if (interaction.containsKey("member")) {
            id = interaction["member"]["user"]["id"];
        } else {
            id = interaction["user"]["id"];
        }

        bool authorised = false;
        for (int i = 0; i < sizeof(botOwnerIds) / sizeof(botOwnerIds[0]); ++i) {
            if (id != botOwnerIds[i]) continue;
            authorised = true;
            pressHome();
            response.content = bleGamepad.isConnected()
                ? "Home button pressed on PS."
                : "Gamepad not connected to PS.";
            discord.sendCommandResponse(
                Discord::Bot::InteractionResponse::CHANNEL_MESSAGE_WITH_SOURCE,
                response
            );
        }
        if (!authorised) {
            response.content = "Access denied.";
            response.flags = Discord::Bot::MessageResponse::Flags::EPHEMERAL;
            discord.sendCommandResponse(
                Discord::Bot::InteractionResponse::CHANNEL_MESSAGE_WITH_SOURCE,
                response
            );
        }
        }
            else if (strcmp(name, "x") == 0) {
        Discord::Bot::MessageResponse response;
        uint64_t id;
        if (interaction.containsKey("member")) {
            id = interaction["member"]["user"]["id"];
        } else {
            id = interaction["user"]["id"];
        }

        bool authorised = false;
        for (int i = 0; i < sizeof(botOwnerIds) / sizeof(botOwnerIds[0]); ++i) {
            if (id != botOwnerIds[i]) continue;
            authorised = true;
            pressX();
            response.content = bleGamepad.isConnected()
                ? "X button pressed on PS."
                : "Gamepad not connected to PS.";
            discord.sendCommandResponse(
                Discord::Bot::InteractionResponse::CHANNEL_MESSAGE_WITH_SOURCE,
                response
            );
        }
    if (!authorised) {
        response.content = "Access denied.";
        response.flags = Discord::Bot::MessageResponse::Flags::EPHEMERAL;
        discord.sendCommandResponse(
            Discord::Bot::InteractionResponse::CHANNEL_MESSAGE_WITH_SOURCE,
            response
        );
    }
}
    // else if (strcmp(name, "psstatus") == 0) {
    //     Discord::Bot::MessageResponse response;
    //     response.content = checkStatus("PS", PSTargetIP);
    //     discord.sendCommandResponse(
    //         Discord::Bot::InteractionResponse::CHANNEL_MESSAGE_WITH_SOURCE,
    //         response
    //     );
    // }

    vTaskDelay(500);
}

void registerCommands() {
    Serial.println("Registering commands...");
    Discord::Interactions::ApplicationCommand cmd;

    /* cmd.name = "ping";
    cmd.type = Discord::Interactions::CommandType::CHAT_INPUT;
    cmd.description = "Ping the bot for a response.";
    Discord::Interactions::registerGlobalCommand(discord.applicationId(), cmd, botToken); */

    cmd.name = "wanip";
    cmd.type = Discord::Interactions::CommandType::CHAT_INPUT;
    cmd.description = "Get WAN IP address.";
    Discord::Interactions::registerGlobalCommand(discord.applicationId(), cmd, botToken);

/*     cmd.name = "pcstatus";
    cmd.description = "Check if PC is online.";
    Discord::Interactions::registerGlobalCommand(discord.applicationId(), cmd, botToken); */

    cmd.name = "reset";
    cmd.type = Discord::Interactions::CommandType::CHAT_INPUT;
    cmd.description = "Restart the bot manually.";
    Discord::Interactions::registerGlobalCommand(discord.applicationId(), cmd, botToken);

    cmd.name = "home";
    cmd.type = Discord::Interactions::CommandType::CHAT_INPUT;
    cmd.description = "Press Home button on PS.";
    Discord::Interactions::registerGlobalCommand(discord.applicationId(), cmd, botToken);

    cmd.name = "x";
    cmd.type = Discord::Interactions::CommandType::CHAT_INPUT;
    cmd.description = "Press X button on PS.";
    Discord::Interactions::registerGlobalCommand(discord.applicationId(), cmd, botToken);


    // cmd.name = "psstatus";
    // cmd.description = "Check if PS is online.";
    // Discord::Interactions::registerGlobalCommand(discord.applicationId(), cmd, botToken);
}

bool isAuthorized(String chat_id) {
  for (int i = 0; i < sizeof(telegramOwnerIds) / sizeof(telegramOwnerIds[0]); ++i) {
    if (chat_id == String(telegramOwnerIds[i])) return true;
  }
  return false;
}

void handleNewMessages(int numNewMessages) {
  for (int i = 0; i < numNewMessages; i++) {
    String chat_id = String(telegramBot.messages[i].chat_id);
    String text = telegramBot.messages[i].text;
    Serial.printf("[TELEGRAM] Received: %s from %s\n", text.c_str(), chat_id.c_str());

    if (text == "/reset") {
        if (isAuthorized(chat_id)) {
            telegramBot.sendMessage(chat_id, "Bot is restarting now...", "");
            Serial.println("[TELEGRAM] Manual reset triggered.");

            telegramBot.last_message_received = telegramBot.messages[i].update_id;
            preferences.putULong("lastMsgId", telegramBot.last_message_received);
            preferences.end(); 

            delay(3000);
            ESP.restart();
        } else {
            telegramBot.sendMessage(chat_id, "Access denied.", "");
        }
    }
/*     else if (text == "/ping") {
      telegramBot.sendMessage(chat_id, "ESP uplink online.", "");
    } */
    else if (text == "/wanip") {
      telegramBot.sendMessage(chat_id, "WAN IP is: " + getWANIP(), "");
    }
    else if (text == "/home") {
    if (isAuthorized(chat_id)) {
        pressHome();
        telegramBot.sendMessage(chat_id,
            bleGamepad.isConnected() ? "Home button pressed on PS." : "Gamepad not connected to PS.", "");
    } else {
        telegramBot.sendMessage(chat_id, "Access denied.", "");
    }
}
else if (text == "/x") {
    if (isAuthorized(chat_id)) {
        pressX();
        telegramBot.sendMessage(chat_id,
            bleGamepad.isConnected() ? "X button pressed on PS." : "Gamepad not connected to PS.", "");
    } else {
        telegramBot.sendMessage(chat_id, "Access denied.", "");
    }
}
/*     else if (text == "/pcstatus") {
      telegramBot.sendMessage(chat_id, checkStatus("PC", PCTargetIP), "");
    } */



    // else if (text == "/psstatus") {
    //   telegramBot.sendMessage(chat_id, checkStatus("PS", PSTargetIP), "");
    // }
    // else if (text == "/start") {
    //     telegramEnabled = true;
    //     botEnabled = false;  // tắt Discord
    //     lastTelegramMessageTime = millis(); // reset timeout
    //     telegramBot.sendMessage(chat_id, "Telegram bot is ON.\n Discord bot is OFF.", "");
    // }
    // else if (text == "/stop") {
    //     telegramEnabled = false;
    //     botEnabled = true;   // bật lại Discord khi Telegram tắt
    //     telegramBot.sendMessage(chat_id, "Telegram bot is OFF.\n Discord bot is ON.", "");
    // }

    else {
      telegramBot.sendMessage(chat_id, "Unknown command.", "");
    }
  }
}

const unsigned long RESET_INTERVAL = 10UL * 60UL * 1000UL; // 15 minutes
unsigned long startTime = 0;  

void sendResetNotification() {
    Serial.println("[SYSTEM] Sending reset notification...");

    HTTPClient http;
    http.begin(discordWebhookURL);
    http.addHeader("Content-Type", "application/json");
    String payload = "{\"content\":\"Bot is restarting \"}";
    int httpCode = http.POST(payload);
    http.end();

    if (telegramEnabled) {
        for (int i = 0; i < sizeof(telegramOwnerIds) / sizeof(telegramOwnerIds[0]); i++) {
            telegramBot.sendMessage(String(telegramOwnerIds[i]), "Bot is restarting", "");
        }
    }
}

void sendStuckNotification() {
    Serial.println("[SYSTEM] STUCK detected -> sending notification...");

    String debugMsg = "BOT STUCK\n";
    debugMsg += "Uptime: " + String(millis() / 1000) + "s\n";
    debugMsg += "Free heap: " + String(ESP.getFreeHeap()) + "\n";
    debugMsg += "WiFi: ";
    debugMsg += (WiFi.status() == WL_CONNECTED) ? "OK" : "DISCONNECTED";

    // ===== DISCORD WEBHOOK =====
    if (WiFi.status() == WL_CONNECTED) {
        HTTPClient http;
        http.begin(discordWebhookURL);
        http.addHeader("Content-Type", "application/json");

        String payload = "{\"content\":\"" + debugMsg + "\"}";
        int httpCode = http.POST(payload);

        Serial.printf("[DISCORD] Webhook status: %d\n", httpCode);
        http.end();
    } else {
        Serial.println("[DISCORD] Skip webhook (no WiFi)");
    }

    // ===== TELEGRAM =====
    if (telegramEnabled && WiFi.status() == WL_CONNECTED) {
        for (int i = 0; i < sizeof(telegramOwnerIds) / sizeof(telegramOwnerIds[0]); i++) {
            telegramBot.sendMessage(String(telegramOwnerIds[i]), debugMsg, "");
        }
    } else {
        Serial.println("[TELEGRAM] Skip (disabled or no WiFi)");
    }
}

void setup() {

    Serial.begin(115200);
    preferences.begin("bot", false);

    esp_task_wdt_init(30, true);
    esp_task_wdt_add(NULL);

    lastLoopAlive = millis();  

    telegramBot.last_message_received = preferences.getULong("lastMsgId", 0);
    Serial.printf("[TELEGRAM] Loaded last_message_received = %lu\n", telegramBot.last_message_received);

    Serial.println("[STATUS] Standby.");
    wifiMulti.addAP(wifiSSID, wifiPassword);
    secured_client.setInsecure();
    discord.onInteraction(on_discord_interaction);

    startTime = millis();
    bleConfig.setWhichSpecialButtons(true, true, true, true, true, true, true, true);
    bleGamepad.begin(&bleConfig);
    gamepadStarted = true;
    Serial.println("[BLE] Gamepad broadcasting...");
}



void loop() {

    if (millis() - lastLoopAlive > STUCK_TIMEOUT) {
        sendStuckNotification();
        delay(2000);
        ESP.restart();
    }
    lastLoopAlive = millis();

    if (!update_wifi_status()) {
        Serial.println("[WIFI] Not connected.");
        delay(1000);
        return;
    }

    esp_task_wdt_reset();

    if (botEnabled) {
        if (!discord.online() && millis() > lastLoginAttempt) {
            lastLoginAttempt = millis() + LOGIN_INTERVAL;
            discord.login(4096);
        }

        discord.update(millis());

        if (discord.online() && !commandsRegistered) {
            registerCommands();
            commandsRegistered = true;
            Serial.println("[DISCORD] Commands registration attempted.");
        }
    }
    
    if (millis() - lastCheckTime > botPollingInterval) {
        int numNewMessages = telegramBot.getUpdates(telegramBot.last_message_received + 1);
        if (numNewMessages) {
            handleNewMessages(numNewMessages);
            lastTelegramMessageTime = millis();
        }
        lastCheckTime = millis();
    }

    /*
    if (telegramEnabled && (millis() - lastTelegramMessageTime > TELEGRAM_TIMEOUT)) {
        telegramEnabled = false;
        botEnabled = true;
        Serial.println("[TELEGRAM] Timeout, no new messages, turn OFF Telegram bot, turn ON Discord.");
    }
    */

    if (millis() - startTime >= RESET_INTERVAL) {
        Serial.println("[SYSTEM] 15min passed -> Restarting Bot...");
        sendResetNotification();
        delay(2000);
        ESP.restart();
    }
}


