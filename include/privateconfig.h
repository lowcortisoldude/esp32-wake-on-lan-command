#ifndef PRIVATECONFIG_H
#define PRIVATECONFIG_H

//Default wifi parameters
const char* wifiSSID = "35.402.5G";
const char* wifiPassword = "1234567890";

//MAC address of the target device
const char* macAddress = "10:F6:0A:04:87:47";

//-----Discord Bot Configuration-----
//Secret bot token
const char* botToken = "MTQ3NTgxNjI0NDg5MTQ4NDM0MA.GdBvzv.3522Ii7VlLiwRioQbl0sQh7xOc5YT0SmVkPW2Q";

// Discord Application ID
const uint64_t applicationId = {1475816244891484340};

const char* discordWebhookURL = "https://discord.com/api/webhooks/1483816479026708612/o15KGntd1cr688TptqmVRjuNpDpIpOtu59Yvn_uIDb5N-Cwxh_t0KQZ61zxt9D1Rw6wO";

//Bot owner's user IDs
uint64_t botOwnerIds[] = {
    847831743763316756ULL
};

// //-----Telegram Bot Configuration-----
const char* telegramToken = "8752832623:AAHvK5Hlf1pOgdg58Wb3-JAuXcHIX9OcB3Q";

const char* telegramOwnerIds[] = {"6043088791"};

//-----Target Device Configuration-----
const char* PCTargetIP = "192.168.0.102";
const char* PSTargetIP = "192.168.1.100";

#endif //PRIVATECONFIG_H