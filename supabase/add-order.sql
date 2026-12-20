-- All My Wavs: lets you drag songs into your own order.
-- Paste this whole file into Supabase > SQL Editor and click Run. Safe to run more than once.

do $$
begin
  if to_regclass('public.demos') is null then
    raise exception 'This Supabase project has no "demos" table, so it is not the one the app uses. Switch to the project whose ID matches NEXT_PUBLIC_SUPABASE_URL in Vercel and run this again. Nothing was changed.';
  end if;
end $$;

alter table public.demos add column if not exists position double precision;

-- Give existing songs a starting order: newest at the top, like before.
update public.demos d
set position = s.rn
from (
  select id, row_number() over (partition by user_id order by created_at desc) as rn
  from public.demos
) s
where d.id = s.id and d.position is null;
