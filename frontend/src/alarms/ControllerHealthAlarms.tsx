import { controllerHealthLabel } from "./controllerHealthLabels";
import { useState } from "react";
import { Alert, Button, Stack, Typography } from "@mui/material";
import { useQuery, useQueryClient } from "@tanstack/react-query";
import { useAuthentication } from "../auth/useAuthentication";
import { useLocalization } from "../localization/useLocalization";
type HealthAlarm = {
  id: number;
  device: string;
  site: string;
  code: string;
  status: string;
  trigger_time: string;
};
type SmsFailoverStatus = {
  bindingId: string;
  device: string;
  site: string;
  smsFailoverConfigReady: boolean;
  smsFailoverAlarmStateReady: boolean;
  smsFailoverEnabled: boolean;
  smsWorkerReady: boolean;
  smsFailoverJournalReady: boolean;
  smsFailoverJournalRecords: number;
  smsFailoverJournalCapacity: number;
  smsFailoverConfigVersion: number | null;
  primaryOutageSeconds: number;
  reportedAt: string | null;
};
export function ControllerHealthAlarms({
  canAcknowledge,
}: {
  canAcknowledge: boolean;
}) {
  const { protectedRequest } = useAuthentication();
  const { language } = useLocalization();
  const cache = useQueryClient();
  const [error, setError] = useState(false);
  const alarms = useQuery({
    queryKey: ["controller-health-alarms"],
    queryFn: () => protectedRequest<HealthAlarm[]>("/controller-health"),
    refetchInterval: 10000,
  });
  const smsStatus = useQuery({
    queryKey: ["controller-sms-failover-status"],
    queryFn: () =>
      protectedRequest<SmsFailoverStatus[]>("/controller-health/status"),
    refetchInterval: 10000,
  });
  return (
    <Stack spacing={1}>
      <Typography variant="h6">
        {language === "ar"
          ? "حالة SMS Failover على أجهزة Main"
          : "Main SMS Failover status"}
      </Typography>
      {smsStatus.isError && (
        <Alert severity="warning">
          {language === "ar"
            ? "تعذر تحميل حالة SMS Failover"
            : "SMS Failover status could not be loaded"}
        </Alert>
      )}
      {(smsStatus.data ?? []).map((item) => {
        const journalHealthy =
          item.smsFailoverJournalReady &&
          item.smsFailoverJournalRecords < item.smsFailoverJournalCapacity;
        const healthy =
          item.smsFailoverConfigReady &&
          (!item.smsFailoverEnabled ||
            (item.smsFailoverAlarmStateReady &&
              item.smsWorkerReady &&
              journalHealthy));
        const severity = !item.reportedAt
          ? "info"
          : healthy
            ? "success"
            : "warning";
        return (
          <Alert severity={severity} key={item.bindingId}>
            <strong>
              {item.site}/{item.device}
            </strong>{" "}
            —{language === "ar" ? "الإعداد مطبق" : "Config applied"}:{" "}
            {item.smsFailoverConfigReady ? "YES" : "NO"};
            {language === "ar" ? "حفظ حالة الإنذار" : "Alarm state"}:{" "}
            {item.smsFailoverAlarmStateReady ? "READY" : "NOT READY"};
            {language === "ar" ? "التفعيل" : "Enabled"}:{" "}
            {item.smsFailoverEnabled ? "YES" : "NO"}; SMS worker:{" "}
            {item.smsWorkerReady ? "READY" : "NOT READY"};
            {language === "ar" ? "السجل" : "Journal"}:{" "}
            {item.smsFailoverJournalReady
              ? item.smsFailoverJournalRecords +
                "/" +
                item.smsFailoverJournalCapacity
              : "NOT READY"}
            ;{language === "ar" ? "الإصدار" : "Revision"}:{" "}
            {item.smsFailoverConfigVersion ?? "—"}
            {item.primaryOutageSeconds > 0
              ? "; " +
                (language === "ar" ? "انقطاع" : "Outage") +
                ": " +
                item.primaryOutageSeconds +
                "s"
              : ""}
          </Alert>
        );
      })}
      <Typography variant="h6">
        {language === "ar"
          ? "إنذارات الكهرباء والتخزين — أولوية قصوى"
          : "Power and storage alarms — highest priority"}
      </Typography>
      {(alarms.isError || error) && (
        <Alert severity="warning">
          {language === "ar"
            ? "تعذر تحميل إنذارات Main"
            : "Main health alarms could not be loaded"}
        </Alert>
      )}
      {(alarms.data ?? [])
        .filter((a) => a.status !== "RECOVERED")
        .map((a) => (
          <Alert
            severity="error"
            key={a.id}
            action={
              canAcknowledge && a.status === "TRIGGERED" ? (
                <Button
                  onClick={() => {
                    void protectedRequest(
                      `/controller-health/${a.id}/acknowledge`,
                      { method: "POST" },
                    )
                      .then(() =>
                        cache.invalidateQueries({
                          queryKey: ["controller-health-alarms"],
                        }),
                      )
                      .catch(() => setError(true));
                  }}
                >
                  {language === "ar" ? "إقرار" : "Acknowledge"}
                </Button>
              ) : undefined
            }
          >
            CRITICAL — {a.site}/{a.device} —{" "}
            {controllerHealthLabel(a.code, language === "ar")} — {a.status} —{" "}
            {a.trigger_time}
          </Alert>
        ))}
    </Stack>
  );
}
