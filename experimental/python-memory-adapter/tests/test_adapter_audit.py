import sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import math
import pytest
from automindai_memory import MemoryRecord, MemoryValidationError, SQLiteMemoryRepository, validate_record
from postgres_memory_repository import PostgresMemoryRepository

class Cursor:
    def __init__(self): self.statements=[]; self.rowcount=1; self.one=None; self.rows=[]; self.closed=False; self.fail=False
    def execute(self,sql,params=None):
        if self.fail: raise RuntimeError('execute failed')
        self.statements.append((sql,params))
    def fetchone(self): return self.one
    def fetchall(self): return self.rows
    def close(self): self.closed=True
class Connection:
    def __init__(self): self.cur=Cursor(); self.committed=False; self.rolled_back=False; self.closed=False
    def cursor(self): return self.cur
    def commit(self): self.committed=True
    def rollback(self): self.rolled_back=True
    def close(self): self.closed=True

def repo_conn():
    c=Connection(); return PostgresMemoryRepository(lambda:c),c

def test_nan_and_infinity_importance_rejected():
    for value in (math.nan, math.inf, -math.inf):
        with pytest.raises(MemoryValidationError): validate_record(MemoryRecord('id','text',importance=value))

def test_bad_types_rejected_consistently():
    with pytest.raises(MemoryValidationError): validate_record(MemoryRecord('id','text',category=None))
    with pytest.raises(MemoryValidationError): validate_record(MemoryRecord('id','text',tags=(1,)))
    with pytest.raises(MemoryValidationError): validate_record(MemoryRecord('id','text',created_at=math.nan))
    with pytest.raises(MemoryValidationError): validate_record(MemoryRecord('id','text',user_approved=1))

def test_ttl_must_be_positive_finite():
    for ttl in (0,-1,math.nan,math.inf):
        with pytest.raises(MemoryValidationError): MemoryRecord.create('x',ttl_seconds=ttl,now=1)

def test_postgres_search_uses_single_character_escape_and_escapes_metacharacters():
    repo,c=repo_conn(); repo.search_text("a!b%c_d")
    sql,params=c.cur.statements[0]
    assert "ESCAPE '!'" in sql
    assert params[1] == "%a!!b!%c!_d%"
    assert c.cur.closed and c.committed and c.closed

def test_cursor_closes_when_execute_fails_and_transaction_rolls_back():
    repo,c=repo_conn(); c.cur.fail=True
    with pytest.raises(RuntimeError): repo.search_text('hello')
    assert c.cur.closed and c.rolled_back and c.closed and not c.committed

def test_record_roundtrip_postgres_jsonb_list():
    repo,c=repo_conn(); c.cur.one=('id','hello','general','conversation',0.7,100,None,['tag'],True)
    got=repo.get('id')
    assert got.tags == ('tag',) and got.user_approved is True

def test_postgres_limit_is_bounded():
    repo,c=repo_conn(); repo.search_text('x',10000)
    assert c.cur.statements[0][1][2] == 100

def test_sqlite_search_hides_expired_records():
    db=SQLiteMemoryRepository(); db.upsert(MemoryRecord.create('expired needle',ttl_seconds=1,now=10,user_approved=True))
    assert db.search_text('needle') == []
    db.close()

def test_sqlite_upsert_get_delete_and_prune():
    db=SQLiteMemoryRepository(); rec=MemoryRecord.create('hello',now=10,user_approved=True)
    db.upsert(rec); assert db.get(rec.memory_id)==rec
    assert db.delete(rec.memory_id) is True and db.delete(rec.memory_id) is False
    exp=MemoryRecord.create('old',ttl_seconds=1,now=10,user_approved=True); db.upsert(exp)
    assert db.prune_expired(now=11)==1
    db.close()

def test_migration_transaction_and_cursor_cleanup():
    repo,c=repo_conn(); repo.migrate()
    sql=' '.join(s for s,_ in c.cur.statements)
    assert 'automindai_schema_migrations' in sql and 'JSONB' in sql
    assert c.cur.closed and c.committed and c.closed

def test_failed_migration_rolls_back_and_closes_cursor():
    repo,c=repo_conn(); c.cur.fail=True
    with pytest.raises(RuntimeError): repo.migrate()
    assert c.cur.closed and c.rolled_back and c.closed


def test_migration_creates_outbox_and_version_two():
    repo,c=repo_conn(); repo.migrate()
    sql=' '.join(s for s,_ in c.cur.statements)
    assert 'automindai_memory_index_outbox' in sql
    assert 'VALUES(1),(2)' in sql
    assert c.cur.closed and c.committed and c.closed

def test_postgres_upsert_enqueues_index_event_in_same_transaction():
    repo,c=repo_conn(); record=MemoryRecord.create('remember me',now=10,user_approved=True)
    repo.upsert(record)
    sql=' '.join(s for s,_ in c.cur.statements)
    assert 'INSERT INTO automindai_memories' in sql
    assert "INSERT INTO automindai_memory_index_outbox(memory_id,operation) VALUES(%s,'upsert')" in sql
    assert c.committed and c.cur.closed and c.closed

def test_postgres_delete_enqueues_tombstone_even_when_record_missing():
    repo,c=repo_conn(); c.cur.rowcount=0
    assert repo.delete('mem-1') is False
    assert len(c.cur.statements)==2
    assert "operation) VALUES(%s,'delete')" in c.cur.statements[1][0]
    assert c.committed and c.cur.closed

def test_postgres_prune_enqueues_tombstones_for_expired_rows():
    repo,c=repo_conn(); c.cur.rows=[('mem-expired',)]
    assert repo.prune_expired(now=100)==1
    assert 'RETURNING memory_id' in c.cur.statements[0][0]
    assert "operation) VALUES(%s,'delete')" in c.cur.statements[1][0]
    assert c.committed and c.cur.closed

def test_postgres_outbox_claim_uses_skip_locked_lease_and_per_id_order():
    repo,c=repo_conn(); c.cur.one=(7,'mem-7','upsert',2)
    event=repo.claim_next_index_event()
    sql,params=c.cur.statements[0]
    assert 'FOR UPDATE SKIP LOCKED' in sql and 'locked_until' in sql
    assert 'prior.memory_id=candidate_event.memory_id' in sql and 'prior.processed_at IS NULL' in sql
    assert event=={'event_id':7,'memory_id':'mem-7','operation':'upsert','attempts':2}
    assert params==(60.0,) and c.committed and c.cur.closed

def test_postgres_delete_rejects_invalid_memory_ids_before_connecting():
    calls=[]
    repo=PostgresMemoryRepository(lambda: calls.append(True))
    for value in ("","contains space","тест","x"*65,None):
        with pytest.raises(ValueError): repo.delete(value)
    assert calls==[]


def test_repositories_reject_unapproved_memory_writes():
    db=SQLiteMemoryRepository()
    with pytest.raises(MemoryValidationError): db.upsert(MemoryRecord.create('no consent',now=10))
    db.close()
    calls=[]
    repo=PostgresMemoryRepository(lambda: calls.append(True))
    with pytest.raises(ValueError): repo.upsert(MemoryRecord.create('no consent',now=10))
    assert calls==[]
