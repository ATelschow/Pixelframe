void Webserver(){
//WIFI

   // Connect to Wi-Fi
  WiFi.begin(ssid, password);
  if (WiFi.status() != WL_CONNECTED) {
    delay(2000);
    Serial.println("Connecting to WiFi..");
  }

  // Print ESP Local IP Address
  Serial.println(WiFi.localIP());

  // Route for root / web page
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send_P(200, "text/html", index_html, processor);
  });

  // GIF list from NAS as JSON, ?refresh=1 reloads the list
  server.on("/giflist", HTTP_GET, [](AsyncWebServerRequest *request){
    if (request->hasParam("refresh")) gifListRefresh = true;
    request->send(200, "application/json", gifJson());
  });

  // select GIF: ?i=<index>, -1 = all one after another
  server.on("/gifselect", HTTP_GET, [](AsyncWebServerRequest *request){
    if (request->hasParam("i"))
      {
      int i = request->getParam("i")->value().toInt();
      gifSelected = (i < 0) ? -1 : i;
      if (i < 0) gifPaused = false;
      gifSelectChanged = true;
      }
    request->send(200, "text/plain", "OK");
  });

  // GIF control: ?cmd=stop|play|next|prev
  server.on("/gifctl", HTTP_GET, [](AsyncWebServerRequest *request){
    if (request->hasParam("cmd"))
      {
      String c = request->getParam("cmd")->value();
      if (c == "stop") gifPaused = true;
      else if (c == "play") { gifPaused = false; gifLastLoad = millis(); }
      else if (c == "next") gifStep = 1;
      else if (c == "prev") gifStep = -1;
      }
    request->send(200, "text/plain", "OK");
  });

   // Route for ota_interface / web page
  server.on("/ota", HTTP_GET, [](AsyncWebServerRequest *request){
    request->send_P(200, "text/html", ota_html, processor);
  });

  // Send a GET request to <ESP_IP>/update?output=<inputMessage1>&state=<inputMessage2>
  server.on("/update", HTTP_GET, [] (AsyncWebServerRequest *request) {
    String inputMessage1;
    String inputMessage2;
   
    // GET input1 value on <ESP_IP>/update?output=<inputMessage1>&state=<inputMessage2>
    if (request->hasParam(PARAM_INPUT_1) && request->hasParam(PARAM_INPUT_2)) {
      inputMessage1 = request->getParam(PARAM_INPUT_1)->value();
      inputMessage2 = request->getParam(PARAM_INPUT_2)->value();

    }
    else {
      inputMessage1 = "No message sent";
      inputMessage2 = "No message sent";
    }

    Serial.print("GPIO: ");
    Serial.print(inputMessage1);
    Serial.print(" - Set to: ");
    Serial.println(inputMessage2);
    request->send(200, "text/plain", "OK");

    int i_inputMessage1 = inputMessage1.toInt();
    int i_inputMessage2 = inputMessage2.toInt();
    if ((i_inputMessage1 == 1 ) && (i_inputMessage2 == 1 )) (GPIO1 = 1);
    if ((i_inputMessage1 == 1 ) && (i_inputMessage2 == 0 )) (GPIO1 = 0);
    if ((i_inputMessage1 == 2 ) && (i_inputMessage2 == 1 )) (GPIO2 = 1);
    if ((i_inputMessage1 == 2 ) && (i_inputMessage2 == 0 )) (GPIO2 = 0);
    if ((i_inputMessage1 == 3 ) && (i_inputMessage2 == 1 )) (GPIO3 = 1);
    if ((i_inputMessage1 == 3 ) && (i_inputMessage2 == 0 )) (GPIO3 = 0);
    // limit values to valid ranges (GPIO6 is used as divisor, GPIO7 as array index)
    if (i_inputMessage1 == 4 ) (GPIO4 = constrain(i_inputMessage2, 0, 255));       // brightness
    if ((i_inputMessage1 == 5 ) && (i_inputMessage2 >= 1) && (i_inputMessage2 <= 10)) (GPIO5 = i_inputMessage2);  // program, ignore unknown
    if (i_inputMessage1 == 6 ) (GPIO6 = constrain(i_inputMessage2, 200, 30000));   // adaption
    if (i_inputMessage1 == 7 ) (GPIO7 = constrain(i_inputMessage2, 0, 31));        // frequency band
    if (i_inputMessage1 == 8 ) (GPIO8 = constrain(i_inputMessage2, 0, 28));        // mover
    // Serial.print("GPIO1: ");
    // Serial.println(GPIO1);

   

  });

//   server.on("/otaupload", HTTP_POST, [](AsyncWebServerRequest *request){
//     // Check if the request has a file attached
//     if(request->hasParam("fileToUpload", true)){
//       AsyncWebParameter* fileParam = request->getParam("fileToUpload", true);

//       // Print the uploaded content directly
//       Serial.println("Uploaded content:");
//       Serial.println(fileParam->value());

//       // Send a response back to the client
//       request->send(200, "text/plain", "File content printed");
//     } else {
//       // No file or invalid request
//       request->send(400, "text/plain", "Invalid request");
//     }
//   });


  server.on("/otaupload", HTTP_POST, [](AsyncWebServerRequest * request) 
  {
    int paramsNr = request->params(); // number of params (e.g., 1)
    Serial.println(paramsNr);
    Serial.println();
    
    const AsyncWebParameter * j = request->getParam(0); // 1st parameter
    Serial.print("Size: ");
    Serial.print(j->value());                     // value ^
    Serial.println();

    request->send(200);
  });
  // Start server
  server.begin();

}