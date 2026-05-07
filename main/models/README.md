# EchoMate Model Slot

Place the packed ESP-DL expression classifier here:

```text
main/models/expression.espdl
```

The first expression model is expected to classify three outputs in this order:

```text
0: NEUTRAL
1: HAPPY
2: SAD
```

The experimental defaults expect a 96x96 RGB888 face crop. If a model uses
GRAY8 or a different input size, update `sdkconfig.expression_dl.defaults`
before building the validation firmware.
