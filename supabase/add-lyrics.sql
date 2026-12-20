-- All My Wavs: adds the Lyrics tab.
-- Paste this whole file into Supabase > SQL Editor and click Run. Safe to run more than once.

do $$
begin
  if to_regclass('public.demos') is null then
    raise exception 'This Supabase project has no "demos" table, so it is not the one the app uses. Switch to the All My Wavs project and run this again. Nothing was changed.';
  end if;
end $$;

-- One row per lyrics folder: its name and the words inside it
create table if not exists public.lyrics (
  id uuid primary key default gen_random_uuid(),
  user_id uuid not null default auth.uid() references auth.users (id) on delete cascade,
  title text not null default 'Untitled',
  body text not null default '',
  created_at timestamptz not null default now(),
  updated_at timestamptz not null default now()
);

alter table public.lyrics enable row level security;

drop policy if exists "own lyrics" on public.lyrics;
create policy "own lyrics" on public.lyrics
  for all to authenticated
  using (user_id = auth.uid())
  with check (user_id = auth.uid());
