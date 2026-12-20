"use client";

import { useState } from "react";
import { supabase } from "@/lib/supabase";

export default function Login() {
  const [mode, setMode] = useState("login"); // "login" | "signup"
  const [email, setEmail] = useState("");
  const [password, setPassword] = useState("");
  const [confirm, setConfirm] = useState("");
  const [error, setError] = useState("");
  const [notice, setNotice] = useState("");
  const [busy, setBusy] = useState(false);

  const signingUp = mode === "signup";

  function switchMode(next) {
    setMode(next);
    setError("");
    setNotice("");
    setConfirm("");
  }

  async function onSubmit(e) {
    e.preventDefault();
    setError("");
    setNotice("");

    if (signingUp) {
      if (password.length < 6) return setError("Password must be at least 6 characters.");
      if (password !== confirm) return setError("Passwords don't match.");
    }

    setBusy(true);
    if (signingUp) {
      const { data, error } = await supabase.auth.signUp({
        email,
        password,
        options: { emailRedirectTo: window.location.origin },
      });
      if (error) setError(error.message);
      else if (!data.session) {
        // Supabase has "Confirm email" turned on: the account exists but must be confirmed first.
        setNotice("Almost done. Check your email and click the link to confirm, then log in.");
        setMode("login");
        setConfirm("");
      }
      // With a session, the page switches to the library on its own.
    } else {
      const { error } = await supabase.auth.signInWithPassword({ email, password });
      if (error) setError(error.message);
    }
    setBusy(false);
  }

  return (
    <main className="login">
      <h1>All My Wavs</h1>
      <form onSubmit={onSubmit}>
        <input type="email" placeholder="Email" value={email}
          onChange={(e) => setEmail(e.target.value)} required autoComplete="email" />
        <input type="password" placeholder={signingUp ? "Create a password" : "Password"} value={password}
          onChange={(e) => setPassword(e.target.value)} required
          autoComplete={signingUp ? "new-password" : "current-password"} />
        {signingUp && (
          <input type="password" placeholder="Type the password again" value={confirm}
            onChange={(e) => setConfirm(e.target.value)} required autoComplete="new-password" />
        )}
        <button type="submit" disabled={busy}>
          {signingUp ? (busy ? "Creating account…" : "Create account") : (busy ? "Logging in…" : "Log in")}
        </button>
        {error && <p className="error">{error}</p>}
        {notice && <p className="notice">{notice}</p>}
      </form>
      <p className="switch">
        {signingUp ? (
          <>Already have an account? <button type="button" onClick={() => switchMode("login")}>Log in</button></>
        ) : (
          <>New here? <button type="button" onClick={() => switchMode("signup")}>Create an account</button></>
        )}
      </p>
    </main>
  );
}
