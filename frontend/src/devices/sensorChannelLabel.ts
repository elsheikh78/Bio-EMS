export function sensorChannelLabel(channel: number, ar: boolean): string {
  return ar ? `القناة ${channel}` : `Channel ${channel}`;
}
