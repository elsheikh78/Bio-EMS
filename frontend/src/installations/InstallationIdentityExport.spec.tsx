import { fireEvent, render, screen, waitFor } from "@testing-library/react";
import { afterEach, describe, expect, it, vi } from "vitest";
import { InstallationBuilder } from "./InstallationBuilder";
import { installationIdentityExport } from "./installationIdentityExport";
import type { InstallationContext } from "./contracts";
import type { InstallationBuilderSnapshot } from "./InstallationBuilder.model";

const context: InstallationContext = {
  installationId: "11111111-1111-4111-8111-111111111111",
  source: "INSTALLER_PROVISIONING_RECEIPT",
  customer: { id: 1, code: "BIO-EGYPT", name: "Bio Egypt" },
  site: {
    id: 2,
    code: "elmanial-001",
    name: "El Manial",
    location: null,
    timezone: null,
  },
};
function show(
  language: "en" | "ar" = "en",
  initialSnapshot?: Record<string, unknown>,
) {
  const submit = vi
    .fn<(snapshot: InstallationBuilderSnapshot) => Promise<void>>()
    .mockResolvedValue(undefined);
  render(
    <InstallationBuilder
      context={context}
      language={language}
      submitting={false}
      initialSnapshot={initialSnapshot}
      onSubmit={submit}
    />,
  );
  return submit;
}
afterEach(() => {
  vi.restoreAllMocks();
  vi.unstubAllGlobals();
});
describe("Installation identity customer record", () => {
  it("copies the authoritative host identity without submitting a draft", async () => {
    const writeText = vi
      .fn<(text: string) => Promise<void>>()
      .mockResolvedValue(undefined);
    vi.stubGlobal("navigator", { clipboard: { writeText } });
    const submit = show();
    fireEvent.click(
      screen.getByRole("button", { name: "Copy installation details" }),
    );
    await screen.findByText("Installation details copied.");
    expect(JSON.parse(writeText.mock.calls[0][0])).toMatchObject({
      installationId: context.installationId,
      customer: context.customer,
      site: { id: 2, code: "elmanial-001", name: "El Manial" },
    });
    expect(submit).not.toHaveBeenCalled();
  });
  it("provides export guidance when clipboard permission is denied", async () => {
    vi.stubGlobal("navigator", {
      clipboard: { writeText: vi.fn().mockRejectedValue(new Error("denied")) },
    });
    show();
    fireEvent.click(
      screen.getByRole("button", { name: "Copy installation details" }),
    );
    await screen.findByText(
      "Could not copy. Use Export installation details instead.",
    );
  });
  it("downloads a JSON record from the Arabic UI with a UUID filename", async () => {
    const createObjectURL = vi.fn().mockReturnValue("blob:identity");
    const revokeObjectURL = vi.fn();
    vi.stubGlobal("URL", { createObjectURL, revokeObjectURL });
    let downloadName: string | undefined;
    vi.spyOn(HTMLAnchorElement.prototype, "click").mockImplementation(function (
      this: HTMLAnchorElement,
    ) {
      downloadName = this.download;
    });
    const submit = show("ar");
    fireEvent.click(
      screen.getByRole("button", { name: "تصدير بيانات التثبيت" }),
    );
    expect(downloadName).toBe(
      `BIO-EMS-Installation-${context.installationId}.json`,
    );
    expect(document.querySelector("a[download]")).toBeNull();
    expect(createObjectURL.mock.calls[0][0]).toBeInstanceOf(Blob);
    expect(submit).not.toHaveBeenCalled();
    await waitFor(
      () => expect(revokeObjectURL).toHaveBeenCalledWith("blob:identity"),
      { timeout: 2000 },
    );
  });
  it("does not include extra receipt fields or accept malformed identity", () => {
    expect(() =>
      installationIdentityExport({
        ...context,
        secret: "not-for-export",
      } as InstallationContext),
    ).toThrow();
    expect(() =>
      installationIdentityExport({
        ...context,
        installationId: "lifecycle-id",
      }),
    ).toThrow();
    expect(Object.keys(installationIdentityExport(context))).toEqual([
      "schemaVersion",
      "product",
      "exportedAt",
      "installationId",
      "source",
      "customer",
      "site",
    ]);
  });
});

it("submits a new installation through the Direct 1-Wire controls, without SIM-D4 fields", async () => {
  const submit = show();
  expect(screen.getByText("Direct DS18B20 · 16 channels")).toBeInTheDocument();
  expect(screen.queryByText("Fitted SIM-D4 modules")).not.toBeInTheDocument();
  fireEvent.change(screen.getByRole("textbox", { name: "Area name" }), {
    target: { value: "Cold room" },
  });
  fireEvent.click(screen.getByRole("button", { name: "Add monitored area" }));
  fireEvent.click(screen.getByRole("button", { name: "Add telemetry" }));
  fireEvent.change(screen.getByRole("textbox", { name: "Telemetry name" }), {
    target: { value: "Probe 1" },
  });
  fireEvent.mouseDown(screen.getByRole("combobox", { name: "1-Wire bus" }));
  fireEvent.click(await screen.findByRole("option", { name: "8" }));
  fireEvent.change(screen.getByRole("textbox", { name: "Sensor ROM" }), {
    target: { value: "2801000000000029" },
  });
  fireEvent.click(
    screen.getByRole("button", { name: "Create installation draft" }),
  );
  expect(submit).toHaveBeenCalledWith(
    expect.objectContaining({
      devices: [
        expect.objectContaining({
          sensorAcquisition: "direct-ds18b20",
          mappings: [
            {
              areaCode: "A01",
              telemetryCode: "S1",
              channel: 1,
              sensorBus: 8,
              sensorRom: "2801000000000029",
            },
          ],
        }),
      ],
    }),
  );
});

it("upgrades an existing Direct device only after an explicit draft selection", async () => {
  const old = {
    sites: [
      {
        code: context.site.code,
        areas: [
          {
            code: "CR1",
            name: "Cold room",
            telemetries: [
              { code: "T1", name: "Probe 1", type: "TEMPERATURE", unit: "°C" },
            ],
          },
        ],
      },
    ],
    devices: [
      {
        deviceId: "D001",
        siteCode: context.site.code,
        sensorAcquisition: "direct-ds18b20",
        firmwareVersion: "0.1.0-pilot.14",
        mappings: [
          {
            areaCode: "CR1",
            telemetryCode: "T1",
            channel: 1,
            sensorBus: 1,
            sensorRom: "2801000000000029",
          },
        ],
      },
    ],
  };
  const submit = show("en", old);
  const save = screen.getByRole("button", {
    name: "Create installation draft",
  });
  fireEvent.click(save);
  expect(submit.mock.calls[0][0].devices[0].firmwareVersion).toBe(
    "0.1.0-pilot.14",
  );
  submit.mockClear();
  fireEvent.mouseDown(
    screen.getByRole("combobox", { name: "Revision firmware · D001" }),
  );
  fireEvent.click(
    await screen.findByRole("option", { name: "0.1.0-pilot.15" }),
  );
  expect(submit).not.toHaveBeenCalled();
  fireEvent.click(save);
  expect(submit.mock.calls[0][0].devices[0]).toMatchObject({
    firmwareVersion: "0.1.0-pilot.15",
    mappings: old.devices[0].mappings,
  });
  expect(old.devices[0].firmwareVersion).toBe("0.1.0-pilot.14");
});
