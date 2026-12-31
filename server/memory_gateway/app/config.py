import os
from dataclasses import dataclass

@dataclass(frozen=True)
class Settings:
    token: str = os.getenv("AUTOMINDAI_MEMORY_TOKEN", "")
    postgres_url: str = os.getenv("DATABASE_URL", "postgresql+psycopg://automindai:change-me@127.0.0.1:5432/automindai")
    qdrant_url: str = os.getenv("QDRANT_URL", "http://127.0.0.1:6333")
    qdrant_collection: str = os.getenv("QDRANT_COLLECTION", "automindai_knowledge")
    vector_size: int = int(os.getenv("EMBEDDING_DIMENSION", "384"))
    embedding_model: str = os.getenv("EMBEDDING_MODEL", "sentence-transformers/paraphrase-multilingual-MiniLM-L12-v2")
    embedding_local_files_only: bool = os.getenv("EMBEDDING_LOCAL_FILES_ONLY", "true").lower() == "true"
    max_body_chars: int = 20000
settings = Settings()
