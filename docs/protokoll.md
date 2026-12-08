# Serielles Protokoll (Version 1)

57600 Baud, 8N1. Eine Nachricht ist eine Zeile:

```
<Nutzlast>*<Prüfsumme>\n
```

Die Prüfsumme ist das XOR aller Bytes der Nutzlast als zwei Hex-Ziffern. Die
Nutzlast enthält keine Zeichen unter 0x20. Eine Zeile ist höchstens 39 Byte lang.

## Dienst → Arduino

| Nutzlast | Bedeutung |
|---|---|
| `?` | Kennung anfragen, Antwort `IMLS …` statt Quittung |
| `L<Zeile><Text>` | Displayzeile 0–3 setzen; kürzerer Text wird mit Leerzeichen gefüllt |
| `G<n><16 Hex>` | eigenes Zeichen 0–7, je Pixelzeile ein Byte |
| `B0` / `B1` | Beleuchtung |
| `C` | alles löschen |
| `Z` | LCD neu initialisieren und alles neu schreiben |
| `P` | Lebenszeichen |

Text sind HD44780-Codes. Die eigenen Zeichen 0–7 stehen auf 0x80–0x87, weil
Steuerzeichen nicht erlaubt sind.

Jeder Befehl wird quittiert, der Dienst wartet darauf:

| Antwort | Bedeutung |
|---|---|
| `K` | verarbeitet |
| `NC` | Prüfsumme falsch |
| `NF` | Format falsch oder Zeile zu lang |
| `NU` | Befehl unbekannt oder ungültig |

## Arduino → Dienst

| Nutzlast | Bedeutung |
|---|---|
| `IMLS <Protokoll> <Sketch> <Spalten> <Zeilen> <I2C>` | Kennung, beim Start und auf `?`; I2C `00` = kein LCD gefunden |
| `R<n>` | Drehgeber um n Rastungen, negativ = gegen den Uhrzeigersinn |
| `S` | kurz gedrückt |
| `H` | lang gedrückt (0,8 s) |

## Netzwerk-Display (ESP8266)

Bei `port = listen://` wartet der Dienst auf TCP-Port 7130. Der ESP
(`arduino/MoonrakerLcdWifi`) steuert LCD und Drehgeber selbst und spricht über
TCP dasselbe Protokoll wie der Nano über USB, Kennung `IMLS 1 esp-<Version> …`.
Dazu kommt eine Nutzlast, die es nur übers Netz gibt:

| Nutzlast | Bedeutung |
|---|---|
| `X` | Dienst gibt das Display frei; der ESP trennt und zeigt seine Druckerauswahl. Keine Quittung |

Der Dienst schickt `X` bei „Drucker wechseln“ und beim Beenden. Übers Netz
wartet er auf Quittungen bis 1,5 s statt 0,5 s. Ein zweites Display wird
abgewiesen, solange eines verbunden ist. Verbindet sich dasselbe Display (gleiche
Adresse) neu, etwa nach einem WLAN-Aussetzer, ersetzt die neue Verbindung die alte.

**Suche:** Der ESP sendet `MLCD?` als UDP-Broadcast an Port 7131. Jeder Dienst
mit `listen://` antwortet direkt an den Absender:

```
MLCD|1|<TCP-Port>|<belegt 0/1>|<Name>|<Zustand>
```

Name und Zustand sind ASCII ohne `|`, höchstens 20 Zeichen, z. B.
`MLCD|1|7130|0|Hypercube|druckt 45%`.

## Regeln

- Vor der Kennung sendet der Dienst ausschließlich `?`. Kommt keine, schließt er
  den Port. Am frisch angesteckten Gerät versucht er es nach 3 s noch einmal,
  danach erst nach `wrong_device_delay` – oder sobald sich der Arduino neu am USB
  anmeldet.
- Kommt 30 s lang keine gültige Nachricht, schaltet der Arduino Display und
  Beleuchtung aus; die nächste gültige schaltet sie wieder ein.
- `?`, `L` und `P` bleiben in allen Protokollversionen gleich. Damit kann der
  Dienst auch auf einem alten Sketch „Sketch veraltet“ anzeigen.
