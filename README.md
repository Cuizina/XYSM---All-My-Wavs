# All My Wavs

A private place to stream and upload my music demos. Log in, see the list, click a title to play it in the player at the bottom. **+ Upload** (top right) adds MP3 or WAV files. The trash icon on a row deletes it after one confirm.

Built with Next.js, Supabase (login, database, file storage) and Vercel (hosting).

## One-time setup

### 1. Supabase
1. In Supabase, click **New project**. Pick any name and password, then wait a minute for it to start.
2. Open **SQL Editor**, paste everything in [`supabase/setup.sql`](supabase/setup.sql), and click **Run**.
3. Open **Authentication → Users → Add user → Create new user**. Enter your email and a password, and tick **Auto Confirm User**.
4. Open **Authentication → Sign In / Providers** and turn **off** "Allow new users to sign up", so nobody else can make an account.
5. Open **Project Settings → API** (or the **Connect** button) and copy the **Project URL** and the **anon public** key.

### 2. Vercel
1. In Vercel, click **Add New → Project** and import this GitHub repository.
2. Under **Environment Variables**, add:
   - `NEXT_PUBLIC_SUPABASE_URL` = the Project URL
   - `NEXT_PUBLIC_SUPABASE_ANON_KEY` = the anon public key
3. Click **Deploy**. Open the link Vercel gives you and log in.

## File size
Supabase's free plan accepts files up to 50 MB each. That fits any MP3 and a WAV up to about 4–5 minutes (16-bit stereo). For longer WAVs, raise the limit under **Storage → Settings** on a paid plan.

## Running locally
```
cp .env.example .env.local   # then fill in the two values
npm install
npm run dev
```
