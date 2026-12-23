import { z } from "zod";

export const hardwareTestRunParamsSchema = z.object({ runId: z.string().uuid() }).strict();
