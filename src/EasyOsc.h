
#ifndef easyOsc_h
#define easyOsc_h

#include <Arduino.h>
#include <ESPmDNS.h>
#include "Dictionary/Dictionary.h"
#include "OSC/OSCMessage.h"
#include "OSC/OSCBoards.h"
#include <functional>
#include <utility>

#ifdef BOARD_HAS_USB_SERIAL
#include "OSC/SLIPEncodedUSBSerial.h"
SLIPEncodedUSBSerial SLIPSerial( thisBoardsSerialUSB );
#else
#include "OSC/SLIPEncodedSerial.h"
SLIPEncodedSerial SLIPSerial(Serial); // Change to Serial1 or Serial2 etc. for boards with multiple serial ports that don’t have Serial
#endif

#ifdef ESP32
#include <WiFi.h>
#include <WiFiUdp.h>
#define WL_MAC_ADDR_LENGTH 6
#endif



class EasyOsc {

    public :
      typedef std::array<uint8_t, 6> MAC_ADDRESS;
      union ADDRESS_CONVERTER {
          MAC_ADDRESS macAddress;
          uint8_t bytes[WL_MAC_ADDR_LENGTH];
      };
    public :
        static MAC_ADDRESS getMacAddress(){
            uint8_t macAdrs[WL_MAC_ADDR_LENGTH];
            WiFi.macAddress(macAdrs);
            ADDRESS_CONVERTER addressConverter;
            memcpy (addressConverter.bytes, macAdrs, WL_MAC_ADDR_LENGTH);
            return addressConverter.macAddress;
        }
        static String getId(){
            MAC_ADDRESS macAddress = getMacAddress();
            String result = "ESP-";
            String byte4 = String(macAddress[3], HEX);
            byte4.toUpperCase();
            String byte5 = String(macAddress[4], HEX);
            byte5.toUpperCase();
            String byte6 = String(macAddress[5], HEX);
            byte6.toUpperCase();
            return result + byte4 + byte5 + byte6;
        }

    struct MessageHandler {
      static bool handlerValidator(OSCMessage & messageIN, String validator) {
        if(validator == "*") return true;
        if (messageIN.size() != validator.length()) return false;
        String knownType = "ifsb";
        uint8_t position = 0;
        bool isValid = true;
        auto c = validator.begin();
        while (c != validator.end()) {
          switch (*c) {
            case 'i' : isValid &= messageIN.isInt(position); break;
            case 'f' : isValid &= messageIN.isFloat(position); break;
            case 's' : isValid &= messageIN.isString(position); break;
            case 'b' : isValid &= messageIN.isBlob(position); break;
            case '*' : isValid &= true; break;
            default : return false;
          }
          c++;
          position++;
        }
        return isValid;
      }
      using MessageHandlerFn = std::function<void(OSCMessage &msg)>;
      MessageHandler() {};
      MessageHandler(MessageHandlerFn dec) : run {std::move(dec)} {};
      MessageHandlerFn run;
      String validator = "*";
      void setValidator(String value){ validator = value; }
      void operator()(OSCMessage &msg) { 
        if(MessageHandler::handlerValidator(msg, validator)){
            this->run(msg);
        }else{
          char buffer[64];
          int result = msg.getAddress(buffer);
          String signature = "";
          for(uint8_t i = 0 ; i < msg.size() ; i ++){
            signature += String(msg.getType(i));
          }
          Serial.println("Wrong singnature for " + String(buffer) + " ! \"" + validator + "\" needed. \"" + signature +"\" recieved.");
        }
      };
    };

    String CONNECTION_TYPE_DICT [3] = { "ACCESS_POINT", "REGULAR_WIFI", "USB_SERIAL" };
    enum CONNECTION_TYPE { ACCESS_POINT, REGULAR_WIFI, USB_SERIAL };

    struct MessageOSC {
      OSCMessage message;
    public :
      MessageOSC(){}
      MessageOSC(String address){ setAddress(address); }
      ~MessageOSC(){
        message.empty();
      }
      MessageOSC & setAddress(String value){
        message.empty();
        char* buffer = new char[value.length() + 1];
        value.toCharArray(buffer, value.length() + 1);
        message.setAddress(buffer);
        delete buffer;
        return *this;
      }
      MessageOSC & add(int32_t value){
        message.add(value);
        return *this;
      }
      MessageOSC & add(float value){
        message.add(value);
        return *this;
      }
      MessageOSC & add(String value){
        char* buffer = new char[value.length() + 1];
        value.toCharArray(buffer, value.length() + 1);
        message.add(buffer);
        delete buffer;
        return *this;
      }
      String toString(){
        String value = "";
        char * buffer = new char[128];
        message.getAddress(buffer);
        value += String(buffer);
        delete buffer;
        value += " ";
        for(uint8_t i = 0 ; i < message.size() ; i++){
          switch(message.getType(i)){
            case 'i': value += String(message.getInt(i)); break;
            case 'f': value += String(message.getFloat(i)); break;
            case 's': 
            {
              char * buffer = new char[128];
              message.getString(i, buffer);
              value += String(buffer);
              delete buffer;
            }
              break;
            default : Serial.print(message.getType(i)); break;
          }
          value += " ";
        }
        value += "\n";
        return value;
      }
      MessageOSC & loopBack(EasyOsc * com){
        switch(com->conf.type){
          case USB_SERIAL :
            SLIPSerial.beginPacket();
            message.send(SLIPSerial);
            SLIPSerial.endPacket();
            break;
          default :
            #ifdef ESP32
            com->Udp.beginPacket(IPAddress(127, 0, 0, 1), com->conf.inPort);
            message.send(com->Udp);
            com->Udp.endPacket();
            #endif
            break;
        }
        return *this;
      }
      MessageOSC & send(EasyOsc * com){
        switch(com->conf.type){
          case USB_SERIAL :
            SLIPSerial.beginPacket();
            message.send(SLIPSerial);
            SLIPSerial.endPacket();
          break;
          default :
            #ifdef ESP32
            com->Udp.beginPacket(com->conf.outIP, com->conf.outPort);
            message.send(com->Udp);
            com->Udp.endPacket();
            #endif
            break;
        }
        return *this;
      }
    };

    struct ConnectionConf {
      String ssid;
      String pwd;
      String hostname;
      uint16_t inPort;
      uint16_t outPort;
      IPAddress outIP;
      CONNECTION_TYPE type;

      IPAddress localIP;
      IPAddress gateway;
      IPAddress subnet;

    public :
      ConnectionConf () { 
        setSSID("easy-OSC")
        .setPWD("")
        .setHostname(getId())
        .setInPort(8888)
        .setOutPort(9999)
        .setOutIP(IPAddress (192, 168, 4, 255))
        .setLocalIP(IPAddress (192, 168, 4, 1))
        .setGateway(IPAddress (192, 168, 4, 1))
        .setSubnet(IPAddress (255, 255, 0, 0))
        .setConType(ACCESS_POINT); 
      }
      ConnectionConf (const ConnectionConf &copy  ) {
        setSSID(copy.ssid);
        setPWD(copy.pwd);
        setHostname(copy.hostname);
        setInPort(copy.inPort);
        setOutPort(copy.outPort);
        setOutIP(copy.outIP);
        setConType(copy.type);
        setLocalIP(copy.localIP);
        setGateway(copy.gateway);
        setSubnet(copy.subnet);
      }
      // ConnectionConf (String ssid = "easy-OSC", String pwd = "", uint16_t inPort = 8888, uint16_t outPort = 9999, IPAddress outIP = IPAddress (192, 168, 4, 255), CONNECTION_TYPE type = ACCESS_POINT) : ssid(ssid), pwd(pwd), inPort(inPort), outPort(outPort), outIP(outIP), type(type){}
      ConnectionConf & setSSID(String value) { 
        ssid = value;
        return *this; 
      }
      ConnectionConf & setPWD(String value) { 
        pwd = value;
        return *this; 
      }
      ConnectionConf & setHostname(String value) { 
        hostname = value;
        return *this; 
      }
      ConnectionConf & setInPort(uint16_t value) { 
        inPort = value;
        return *this; 
      }
      ConnectionConf & setOutPort(uint16_t value) { 
        outPort = value;
        return *this; 
      }
      ConnectionConf & setOutIP(IPAddress value) { 
        outIP = value;
        return *this; 
      }

      ConnectionConf & setLocalIP(IPAddress value) { 
        localIP = value;
        return *this; 
      }

      ConnectionConf & setGateway(IPAddress value) { 
        gateway = value;
        return *this; 
      }

      ConnectionConf & setSubnet(IPAddress value) { 
        subnet = value;
        return *this; 
      }
      
      ConnectionConf & setConType(CONNECTION_TYPE value) { 
        type = value;
        return *this; 
      }
      String toString(){
        return 
          "conType : " + String((uint8_t)type) + "\n" +
          "SSID    : " + ssid + "\n" +
          "pwd     : " + pwd + "\n" +
          "hostname : " + hostname + "\n" +
          "localIP   : " + localIP.toString()+ "\n" + 
          "gateway   : " + gateway.toString() +"\n" + 
          "subnet   : " + subnet.toString() + "\n" + 
          "inPort  : " + String(inPort) + "\n" +
          "outPort : " + String(outPort) + "\n" +
          "outIP   : " + outIP.toString() + "\n";
      }
    };

    #ifdef ESP32
      EasyOsc (ConnectionConf conf = ConnectionConf()) : conf(conf) {}
    #else
      EasyOsc () {}
    #endif

    #ifdef ESP32
      typedef bool (*Function)(void);
      IPAddress begin(Function action, Function after) {
        switch (conf.type) {
          case USB_SERIAL : break;

          case REGULAR_WIFI:
            WiFi.mode(WIFI_MODE_NULL);
            WiFi.setHostname(conf.hostname.c_str());
            
            WiFi.mode(WIFI_STA);

            if (!WiFi.config(conf.localIP, conf.gateway, conf.subnet)) {
               Serial.println("STA Failed to configure");
            }
            
            if(conf.pwd.equals(""))WiFi.begin(conf.ssid);
            else WiFi.begin(conf.ssid, conf.pwd);
            Serial.println("Connecting on : " + conf.ssid);
            while(WiFi.status() != WL_CONNECTED){
              delay(500);
              action();
            }
            Serial.println("\nDone");

            if (MDNS.begin(conf.hostname.c_str())) {
              Serial.println("MDNS responder started");
            }

            Udp.begin(conf.inPort);
           return WiFi.localIP();

          case ACCESS_POINT:
            WiFi.mode(WIFI_MODE_NULL);
            WiFi.setHostname(conf.hostname.c_str());
            
            WiFi.mode(WIFI_AP);
            
            if (!WiFi.config(conf.localIP, conf.gateway, conf.subnet)) {
               Serial.println("STA Failed to configure");
            }

            if(conf.pwd.equals("")){
              if(!WiFi.softAP(conf.ssid)){
                Serial.println("Soft AP creation failed.");
                while(1);
              }
            } else {
              if(!WiFi.softAP(conf.ssid, conf.pwd)){
                Serial.println("Soft AP creation failed.");
                while(1);
              }
            }
            if (MDNS.begin(conf.hostname.c_str())) {
              Serial.println("MDNS responder started");
            }

            Udp.begin(conf.inPort);
            return WiFi.softAPIP();
        }
        return IPAddress();
      }
    #else
      void begin() {
        conf.con_type = USB_SERIAL;
      }
    #endif

    IPAddress getIp(){
      switch (conf.type) {
        case USB_SERIAL : break;
        case REGULAR_WIFI : return WiFi.localIP();
        case ACCESS_POINT : return WiFi.softAPIP();
      }
      return IPAddress();
    }

    String onMessage(String address, String validator, MessageHandler handler) {
      handler.setValidator(validator);
      return onMessage(address, handler);
    }

    String onMessage(String address, MessageHandler handler) {
      listeners.set(address, handler);
      return address +  " \"" + handler.validator + "\"\n";
    }

    void update() {
      OSCMessage messageIN;
      int size;

      switch(conf.type){
        case USB_SERIAL : 
          if (SLIPSerial.available())
            while (!SLIPSerial.endofPacket())
              while (SLIPSerial.available())
                messageIN.fill(SLIPSerial.read());
        break;
        default : 
          #ifdef ESP32
            if ( (size = Udp.parsePacket()) > 0)
              while (size--) messageIN.fill(Udp.read());
          #endif
        break;
      }
      
      if (messageIN.hasError()) return;

      if(listeners.contains("*")){
        listeners.get("*")(messageIN);
      }
      
      char buffer[64];
      int result = messageIN.getAddress(buffer);

      if (listeners.contains(buffer)){
        listeners.get(buffer)(messageIN);
      }
    }

    String toString(){
      IPAddress ip = getIp();
      String t = 
        "conType : " + CONNECTION_TYPE_DICT[(uint8_t)conf.type] + "(" + String((uint8_t)conf.type) + ")" +"\n" +
        "SSID    : " + conf.ssid + "\n" +
        "pwd     : " + conf.pwd + "\n" +
        "localIP : " + conf.localIP.toString() + "\n" +
        "outIP   : " + conf.outIP.toString() + "\n" +
        "routerIP: " + conf.gateway.toString() + "\n" +
        "subnetIP: " + conf.subnet.toString() + "\n" +
        "hostname: " + conf.hostname  + "\n" +
        "OSC inPort : " + String(conf.inPort) + "\n" +
        "OSC outPort: " + String(conf.outPort);
      return t;
    }

    ConnectionConf conf;
    WiFiUDP Udp;
  private :
    Dictionary<String, MessageHandler> listeners;
};


#endif //easyOsc_h