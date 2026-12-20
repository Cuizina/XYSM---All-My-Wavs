import * as tus from "tus-js-client";
import { supabase, BUCKET } from "@/lib/supabase";

// Supabase's resumable upload endpoint. Files go up in 6 MB pieces, so large
// WAVs (up to whatever limit is set in Supabase) upload reliably and retry after a
// dropped connection.
function endpoint() {
  const url = new URL(process.env.NEXT_PUBLIC_SUPABASE_URL || "https://placeholder.supabase.co");
  // Use the direct storage host (faster for big files) on hosted Supabase.
  if (url.hostname.endsWith(".supabase.co") && !url.hostname.includes(".storage.")) {
    url.hostname = url.hostname.replace(/\.supabase\.co$/, ".storage.supabase.co");
  }
  return `${url.origin}/storage/v1/upload/resumable`;
}

function contentTypeFor(file) {
  if (file.type) return file.type;
  return file.name.toLowerCase().endsWith(".wav") ? "audio/wav" : "audio/mpeg";
}

export async function uploadResumable(file, path, onProgress) {
  const { data } = await supabase.auth.getSession();
  const token = data.session?.access_token;
  if (!token) throw new Error("You are logged out. Log in again.");

  return new Promise((resolve, reject) => {
    const upload = new tus.Upload(file, {
      endpoint: endpoint(),
      retryDelays: [0, 3000, 5000, 10000, 20000],
      headers: {
        authorization: `Bearer ${token}`,
        apikey: process.env.NEXT_PUBLIC_SUPABASE_ANON_KEY || "",
      },
      uploadDataDuringCreation: true,
      storeFingerprintForResuming: false,
      chunkSize: 6 * 1024 * 1024, // Supabase requires exactly 6 MB
      metadata: {
        bucketName: BUCKET,
        objectName: path,
        contentType: contentTypeFor(file),
        cacheControl: "3600",
      },
      onError: (err) => {
        const body = err?.originalResponse?.getBody?.();
        let msg = err.message;
        try { msg = JSON.parse(body).message || msg; } catch {}
        if (/maximum allowed size|too large|413/i.test(String(msg) + String(body))) {
          msg = "File is bigger than your Supabase upload limit (Storage → Settings).";
        }
        reject(new Error(msg));
      },
      onProgress: (sent, total) => onProgress?.(Math.floor((sent / total) * 100)),
      onSuccess: () => resolve(),
    });
    upload.start();
  });
}
