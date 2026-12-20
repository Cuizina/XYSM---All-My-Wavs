-- All My Wavs: paste this whole file into Supabase > SQL Editor and click Run.

-- 1. The list of demos
create table if not exists public.demos (
  id uuid primary key default gen_random_uuid(),
  user_id uuid not null default auth.uid() references auth.users (id) on delete cascade,
  title text not null,
  path text not null,
  created_at timestamptz not null default now(),
  position double precision
);

-- Lets you drag songs into your own order (also in add-order.sql)
alter table public.demos add column if not exists position double precision;

-- V1 / V2 sections (also in add-sections.sql)
alter table public.demos add column if not exists section text not null default 'v1';
alter table public.demos drop constraint if exists demos_section_check;
alter table public.demos add constraint demos_section_check check (section in ('v1', 'v2'));

alter table public.demos enable row level security;

drop policy if exists "own demos" on public.demos;
create policy "own demos" on public.demos
  for all to authenticated
  using (user_id = auth.uid())
  with check (user_id = auth.uid());

-- Lyrics tab (also in add-lyrics.sql)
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

-- 2. A private storage bucket for the audio files
insert into storage.buckets (id, name, public)
values ('demos', 'demos', false)
on conflict (id) do nothing;

-- Each user can only touch files inside their own folder
drop policy if exists "own audio read" on storage.objects;
drop policy if exists "own audio insert" on storage.objects;
drop policy if exists "own audio delete" on storage.objects;

create policy "own audio read" on storage.objects
  for select to authenticated
  using (bucket_id = 'demos' and (storage.foldername(name))[1] = auth.uid()::text);

create policy "own audio insert" on storage.objects
  for insert to authenticated
  with check (bucket_id = 'demos' and (storage.foldername(name))[1] = auth.uid()::text);

create policy "own audio delete" on storage.objects
  for delete to authenticated
  using (bucket_id = 'demos' and (storage.foldername(name))[1] = auth.uid()::text);
