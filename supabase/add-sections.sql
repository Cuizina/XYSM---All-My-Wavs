-- All My Wavs: adds the V1 and V2 sections.
-- Paste this whole file into Supabase > SQL Editor and click Run. Safe to run more than once.
-- Every song you already have starts in V1.

do $$
begin
  if to_regclass('public.demos') is null then
    raise exception 'This Supabase project has no "demos" table, so it is not the one the app uses. Switch to the project whose ID matches NEXT_PUBLIC_SUPABASE_URL in Vercel and run this again. Nothing was changed.';
  end if;
end $$;

-- Song order (same as add-order.sql, in case that was skipped)
alter table public.demos add column if not exists position double precision;
update public.demos d
set position = s.rn
from (
  select id, row_number() over (partition by user_id order by created_at desc) as rn
  from public.demos
) s
where d.id = s.id and d.position is null;

-- Which section a song is in: 'v1' or 'v2'
alter table public.demos add column if not exists section text not null default 'v1';
alter table public.demos drop constraint if exists demos_section_check;
alter table public.demos add constraint demos_section_check check (section in ('v1', 'v2'));
