/// Operating mode reported by the robot firmware.
enum RobotMode { idle, manual, auto, emergencyStopped }

const Object _statusValueNotProvided = Object();

/// Live status reported by the robot. Null means the firmware did not
/// provide that measurement; it must never be displayed as a real zero.
class RobotStatus {
  const RobotStatus({
    this.batteryPercent,
    this.batteryVoltageMv,
    this.mode = RobotMode.idle,
    this.signalStrengthPercent,
    this.latencyMs,
    this.isMoving,
    this.speedPercent,
    this.servoAngles = const {},
  });

  final int? batteryPercent;
  final int? batteryVoltageMv;
  final RobotMode mode;
  final int? signalStrengthPercent;
  final int? latencyMs;
  final bool? isMoving;
  final int? speedPercent;

  /// Servo target angles reported by the ESP32, keyed by app channel 1..8.
  /// These are commanded PWM targets, not physical position-sensor readings.
  final Map<int, int> servoAngles;

  RobotStatus copyWith({
    Object? batteryPercent = _statusValueNotProvided,
    Object? batteryVoltageMv = _statusValueNotProvided,
    RobotMode? mode,
    Object? signalStrengthPercent = _statusValueNotProvided,
    Object? latencyMs = _statusValueNotProvided,
    Object? isMoving = _statusValueNotProvided,
    Object? speedPercent = _statusValueNotProvided,
    Map<int, int>? servoAngles,
  }) {
    return RobotStatus(
      batteryPercent: identical(batteryPercent, _statusValueNotProvided)
          ? this.batteryPercent
          : batteryPercent as int?,
      batteryVoltageMv: identical(batteryVoltageMv, _statusValueNotProvided)
          ? this.batteryVoltageMv
          : batteryVoltageMv as int?,
      mode: mode ?? this.mode,
      signalStrengthPercent:
          identical(signalStrengthPercent, _statusValueNotProvided)
              ? this.signalStrengthPercent
              : signalStrengthPercent as int?,
      latencyMs: identical(latencyMs, _statusValueNotProvided)
          ? this.latencyMs
          : latencyMs as int?,
      isMoving: identical(isMoving, _statusValueNotProvided)
          ? this.isMoving
          : isMoving as bool?,
      speedPercent: identical(speedPercent, _statusValueNotProvided)
          ? this.speedPercent
          : speedPercent as int?,
      servoAngles: servoAngles ?? this.servoAngles,
    );
  }

  static int? _readInt(Map<String, String> fields, String key) {
    final raw = fields[key];
    if (raw == null || raw.toUpperCase() == 'NA') return null;
    return int.tryParse(raw);
  }

  /// Parses newline-delimited firmware telemetry such as:
  /// STATUS:MODE=MANUAL,ESTOP=0,MOVE=1,SPEED=50,BAT=NA,VOLT_MV=NA,S1=90
  static RobotStatus fromStatusLine(String line, RobotStatus previous) {
    if (!line.startsWith('STATUS:')) return previous;

    final fields = <String, String>{};
    for (final pair in line.substring('STATUS:'.length).split(',')) {
      final parts = pair.split('=');
      if (parts.length == 2) fields[parts[0].trim()] = parts[1].trim();
    }

    final mode = switch (fields['MODE']?.toUpperCase()) {
      'MANUAL' => RobotMode.manual,
      'AUTO' => RobotMode.auto,
      'ESTOP' || 'EMERGENCY_STOP' || 'EMERGENCY_STOPPED' =>
        RobotMode.emergencyStopped,
      _ => previous.mode,
    };

    final moveRaw = fields['MOVE'];
    final movement = switch (moveRaw) {
      '1' || 'TRUE' => true,
      '0' || 'FALSE' => false,
      _ => previous.isMoving,
    };

    final angles = <int, int>{...previous.servoAngles};
    for (var channel = 1; channel <= 8; channel++) {
      final value = _readInt(fields, 'S$channel');
      if (value != null) angles[channel] = value.clamp(0, 180).toInt();
    }

    return RobotStatus(
      batteryPercent: _readInt(fields, 'BAT_PCT') ?? _readInt(fields, 'BAT'),
      batteryVoltageMv:
          _readInt(fields, 'VOLT_MV') ?? _readInt(fields, 'BAT_MV'),
      mode: mode,
      signalStrengthPercent: _readInt(fields, 'SIG'),
      latencyMs: _readInt(fields, 'LAT') ?? previous.latencyMs,
      isMoving: movement,
      speedPercent: _readInt(fields, 'SPEED') ?? previous.speedPercent,
      servoAngles: angles,
    );
  }
}
