CREATE TABLE scores (
  no bigint GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
  game_id text NOT NULL UNIQUE,
  score integer NOT NULL CHECK (score >= 0),
  kills integer NOT NULL CHECK (kills >= 0),
  time_s integer NOT NULL CHECK (time_s >= 0),
  created_at timestamptz NOT NULL DEFAULT now()
);
