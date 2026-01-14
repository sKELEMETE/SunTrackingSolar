#include <ESP8266WiFi.h>
#include <Servo.h>

const char* ssid = "SolarTracker";
const char* password = "12345678";

Servo s;
const int servoPin = D4;
const int ldr1Pin = D5;
const int ldr2Pin = D6;
const int ledPin = D7;


int angle = 90;
const int stepDeg = 1;

const float R1 = 100000.0;
const float R2 = 10000.0;
const float ADC_RESOLUTION = 1024.0;
const float V_REF = 3.3;

WiFiServer server(80);

const int HISTORY_SIZE = 100;
float vinHistory[HISTORY_SIZE];
int histIndex = 0;
unsigned long lastSample = 0;

void setup() {
  Serial.begin(115200);
  s.attach(servoPin);
  s.write(angle);
  pinMode(ldr1Pin, INPUT);
  pinMode(ldr2Pin, INPUT);
  pinMode(ledPin, OUTPUT);
  digitalWrite(ledPin, HIGH);
  WiFi.softAP(ssid, password);
  server.begin();
  for(int i=0;i<HISTORY_SIZE;i++) vinHistory[i]=0.0;
}

void loop() {
  int rawADC = analogRead(A0);
  float Vout = rawADC * (V_REF / ADC_RESOLUTION);
  float Vin = Vout * ((R1 + R2) / R2);

  int l1 = digitalRead(ldr1Pin);
  int l2 = digitalRead(ldr2Pin);

  static int stableCount = 0;
  static String lastCmd = "Hold";
  String cmd = "Hold";
  if (l1 == HIGH && l2 == LOW) cmd = "Left";
  else if (l2 == HIGH && l1 == LOW) cmd = "Right";

  if (cmd == lastCmd) stableCount++;
  else { stableCount = 0; lastCmd = cmd; }

  String status = lastCmd;
  if (stableCount >= 10) {
    if (lastCmd == "Left") moveTo(0);
    else if (lastCmd == "Right") moveTo(180);
    else hold();
  }

  if (millis() - lastSample >= 1000) {
    lastSample = millis();
    vinHistory[histIndex] = Vin;
    histIndex = (histIndex + 1) % HISTORY_SIZE;
  }

  WiFiClient client = server.available();
  if (client) {
    String req = client.readStringUntil('\n');
    client.readStringUntil('\n');

    if (req.indexOf("GET /data") >= 0) {
      String json = "{";
      json += "\"status\":\"" + status + "\",";
      json += "\"voltage\":" + String(Vin,2) + ",";
      json += "\"ldr1\":" + String(l1) + ",";
      json += "\"ldr2\":" + String(l2) + ",";
      json += "\"angle\":" + String(angle) + ",";
      json += "\"hist\":[";
      for(int i=0;i<HISTORY_SIZE;i++){
        int idx = (histIndex+i)%HISTORY_SIZE;
        json += String(vinHistory[idx],2);
        if(i<HISTORY_SIZE-1) json+=",";
      }
      json += "]}";
      client.println("HTTP/1.1 200 OK");
      client.println("Content-Type: application/json");
      client.println("Connection: close\n");
      client.print(json);
      return;
    }

    String html = "";
    html += "<!DOCTYPE html><html><head><title>Solar Tracker</title>";
    html += "<style>";
    html += "body{margin:0;padding:0;text-align:center;font-family:Arial;background:#1f1f1f;color:#fff;}";
    html += ".box{margin-top:40px;padding:20px;width:90%;max-width:900px;border-radius:16px;background:#262626;display:inline-block;}";
    html += ".header{font-size:50px;margin-bottom:30px;}";
    html += ".item{font-size:28px;margin:10px 0;}";
    html += ".tag{color:#0fda79;font-weight:bold;}";
    html += "canvas{width:48%;height:250px;margin:10px;border-radius:10px;background:#111;display:inline-block;}";
    html += "</style>";
    html += "<script>";
    html += "async function update(){";
    html += "let res=await fetch('/data');";
    html += "let d=await res.json();";
    html += "document.getElementById('st').innerHTML=d.status;";
    html += "document.getElementById('vo').innerHTML=d.voltage+' V';";
    html += "document.getElementById('l1').innerHTML=d.ldr1;";
    html += "document.getElementById('l2').innerHTML=d.ldr2;";
    html += "document.getElementById('an').innerHTML=d.angle+'°';";
    html += "drawStutter(d.hist);drawSmooth(d.hist);";
    html += "setTimeout(update,1000);};";

    html += "function drawStutter(arr){";
    html += "let c=document.getElementById('chart');";
    html += "let ctx=c.getContext('2d');";
    html += "ctx.clearRect(0,0,c.width,c.height);";
    html += "ctx.beginPath();";
    html += "let max=Math.max(...arr); let min=Math.min(...arr); if(max==min){max+=1;min-=1;}";
    html += "let step=c.width/arr.length;";
    html += "for(let i=0;i<arr.length;i++){let y=c.height-(arr[i]-min)/(max-min)*c.height;";
    html += "if(i==0) ctx.moveTo(i*step,y); else ctx.lineTo(i*step,y);}";
    html += "ctx.strokeStyle='#0fda79';ctx.lineWidth=2;ctx.stroke();}";

    html += "function drawSmooth(arr){";
    html += "let c=document.getElementById('smooth');";
    html += "let ctx=c.getContext('2d');";
    html += "ctx.clearRect(0,0,c.width,c.height);";
    html += "ctx.beginPath();";
    html += "let max=Math.max(...arr); let min=Math.min(...arr); if(max==min){max+=1;min-=1;}";
    html += "let step=c.width/arr.length; let windowSize=10;";
    html += "for(let i=0;i<arr.length;i++){";
    html += "let sum=0;let count=0;";
    html += "for(let j=i-windowSize;j<=i+windowSize;j++){";
    html += "if(j>=0&&j<arr.length){sum+=arr[j];count++;}}";
    html += "let y=c.height-(sum/count-min)/(max-min)*c.height;";
    html += "if(i==0) ctx.moveTo(i*step,y); else ctx.lineTo(i*step,y);}";
    html += "ctx.strokeStyle='#f39c12';ctx.lineWidth=2;ctx.stroke();}";
    html += "window.onload=update;";
    html += "</script>";
    html += "</head><body>";
    html += "<div class='box'>";
    html += "<div class='header'>Solar Tracker</div>";
    html += "<div class='item'>Status: <span id='st' class='tag'></span></div>";
    html += "<div class='item'>Voltage: <span id='vo' class='tag'></span></div>";
    html += "<div class='item'>LDR1: <span id='l1' class='tag'></span> | LDR2: <span id='l2' class='tag'></span></div>";
    html += "<div class='item'>Angle: <span id='an' class='tag'></span></div>";
    html += "<canvas id='chart'></canvas>";
    html += "<canvas id='smooth'></canvas>";
    html += "</div></body></html>";

    client.println("HTTP/1.1 200 OK");
    client.println("Content-type:text/html");
    client.println("Connection: close\n");
    client.print(html);
  }
}

void moveTo(int target){
  if (abs(angle - target) > stepDeg) {
    if (angle < target) angle += stepDeg;
    else angle -= stepDeg;
    s.write(angle);
  }
}

void hold(){
  s.write(angle);
}
