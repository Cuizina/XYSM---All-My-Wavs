# All My Wavs

A private place to stream and upload my music demos. Log in and you see two sections, **V1** (rough demos) and **V2** (further along), both closed. Click a section to open it, then click a title to play it in the player at the bottom. Each section has its own **+ Upload** button for MP3 or WAV files, and you can drag a song into the other section (drop it on a song to place it there, or on the section name to put it at the top). The **V2 →** / **← V1** button on a row also moves a song across. Skip and previous stay inside the section that's playing. The trash icon on a row deletes it after one confirm. Click and drag a song up or down to change the order (on a phone, press and hold a song for a moment, then drag); the order is saved.

The **Demos** / **Lyrics** tabs at the top switch between the music and your lyrics. In Lyrics, **+ New** makes a lyrics folder and opens it. Each folder is one long page of plain text that saves by itself as you type; **← All lyrics** takes you back to the list. The pencil renames a folder and the trash icon deletes it. The player keeps going while you write.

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

### Turning on drag to reorder (one time, for an existing setup)
Open **SQL Editor** in Supabase, paste everything in [`supabase/add-order.sql`](supabase/add-order.sql), and click **Run**. Until then the list keeps showing newest first and dragging won't save.

### Turning on V1 and V2 (one time, for an existing setup)
Open **SQL Editor** in Supabase, paste everything in [`supabase/add-sections.sql`](supabase/add-sections.sql), and click **Run**. All your existing songs start in V1.

### Turning on Lyrics (one time, for an existing setup)
Open **SQL Editor** in Supabase, paste everything in [`supabase/add-lyrics.sql`](supabase/add-lyrics.sql), and click **Run**.

## File size and space
WAV files are converted to 320 kbps MP3 in your browser before they upload, so a 70 MB WAV becomes about 10 MB. MP3s upload as they are. Uploads go up in 6 MB pieces (Supabase resumable uploads), with a progress percentage on the Upload button.

- **Free plan:** 1 GB of total storage and 50 MB per file. With WAVs converted to MP3, that is roughly 100 four-minute songs.
- **Pro plan ($25/month):** 100 GB of storage included. Set the per-file limit under **Storage → Settings → Upload file size limit** (100 MB covers 70 MB WAVs).

## Running locally
```
cp .env.example .env.local   # then fill in the two values
npm install
npm run dev
```
