import React, { useState, useEffect, useCallback } from 'react';
import { useNavigate } from 'react-router-dom';
import {
  Folder, FileText, ChevronRight, CornerLeftUp, LogOut, RefreshCw,
  Shield, AlertTriangle, BookOpen, HardDrive, Clock
} from 'lucide-react';
import api from '../api';

// ─── Tab constants ────────────────────────────────────────────────────────────
const TAB_EXPLORER  = 'explorer';
const TAB_JOURNALING = 'journaling';

// ─── Journaling Table ─────────────────────────────────────────────────────────
function JournalingTable({ partId }) {
  const [entries,   setEntries]  = useState([]);
  const [loading,   setLoading]  = useState(true);
  const [notExt3,   setNotExt3]  = useState(false);
  const [fetchErr,  setFetchErr] = useState('');

  const load = useCallback(async () => {
    if (!partId) return;
    setLoading(true); setNotExt3(false); setFetchErr('');
    try {
      const res = await api.get(`/api/journaling?id=${partId}`);
      setEntries(res.data);
    } catch (err) {
      if (err.response?.status === 400) {
        const msg = err.response.data?.error || '';
        if (msg === 'not_ext3') setNotExt3(true);
        else setFetchErr(msg || 'Error consultando journaling.');
      } else {
        setFetchErr('Error de red al consultar journaling.');
      }
    }
    setLoading(false);
  }, [partId]);

  useEffect(() => { load(); }, [load]);

  const BADGE = {
    mkdir:  { bg: 'rgba(99,102,241,0.25)',  color: '#a5b4fc' },
    mkfile: { bg: 'rgba(52,211,153,0.2)',   color: '#6ee7b7' },
    remove: { bg: 'rgba(239,68,68,0.2)',    color: '#fca5a5' },
    rename: { bg: 'rgba(251,191,36,0.2)',   color: '#fde68a' },
    copy:   { bg: 'rgba(14,165,233,0.2)',   color: '#7dd3fc' },
    move:   { bg: 'rgba(168,85,247,0.2)',   color: '#d8b4fe' },
    chmod:  { bg: 'rgba(245,158,11,0.2)',   color: '#fcd34d' },
    chown:  { bg: 'rgba(20,184,166,0.2)',   color: '#5eead4' },
  };

  const badge = (op) => {
    const s = BADGE[op] || { bg: 'rgba(255,255,255,0.1)', color: '#e2e8f0' };
    return (
      <span style={{
        background: s.bg, color: s.color, padding: '3px 8px',
        borderRadius: '4px', fontWeight: 600, fontSize: '12px',
        fontFamily: 'monospace', letterSpacing: '0.5px'
      }}>
        {op}
      </span>
    );
  };

  if (loading) return (
    <div style={{ display: 'flex', justifyContent: 'center', alignItems: 'center', height: '300px', color: 'var(--text-secondary)' }}>
      Cargando bitácora…
    </div>
  );

  if (notExt3) return (
    <div style={{ display: 'flex', flexDirection: 'column', alignItems: 'center', justifyContent: 'center', height: '300px', gap: '15px' }}>
      <AlertTriangle size={52} color="#f59e0b" />
      <p style={{ color: '#fde68a', fontSize: '16px', textAlign: 'center', maxWidth: '380px' }}>
        <strong>El Journaling es exclusivo del sistema de archivos EXT3.</strong><br />
        La partición <code style={{ background: 'rgba(255,255,255,0.1)', padding: '2px 6px', borderRadius: '4px' }}>{partId}</code> no está formateada en EXT3.
      </p>
    </div>
  );

  if (fetchErr) return (
    <div style={{ display: 'flex', flexDirection: 'column', alignItems: 'center', justifyContent: 'center', height: '300px', gap: '15px' }}>
      <AlertTriangle size={52} color="#ef4444" />
      <p style={{ color: '#fca5a5' }}>{fetchErr}</p>
    </div>
  );

  if (entries.length === 0) return (
    <div style={{ display: 'flex', flexDirection: 'column', alignItems: 'center', justifyContent: 'center', height: '300px', gap: '12px', color: 'var(--text-secondary)' }}>
      <BookOpen size={48} style={{ opacity: 0.4 }} />
      <p>La bitácora está vacía. Ejecuta comandos de modificación en EXT3.</p>
    </div>
  );

  return (
    <div style={{ overflowX: 'auto' }}>
      <table style={{ width: '100%', borderCollapse: 'collapse', fontSize: '14px' }}>
        <thead>
          <tr style={{ borderBottom: '1px solid var(--panel-border)', background: 'rgba(0,0,0,0.3)' }}>
            {['#', 'Operación', 'Ruta Afectada', 'Contenido', 'Fecha / Hora'].map(h => (
              <th key={h} style={{ padding: '10px 14px', textAlign: 'left', color: 'var(--text-secondary)', fontWeight: 600, fontSize: '12px', textTransform: 'uppercase', letterSpacing: '0.5px' }}>
                {h}
              </th>
            ))}
          </tr>
        </thead>
        <tbody>
          {entries.map((e, i) => (
            <tr key={i} style={{ borderBottom: '1px solid rgba(255,255,255,0.04)', transition: 'background 0.15s' }}
              onMouseOver={ev => ev.currentTarget.style.background = 'rgba(255,255,255,0.03)'}
              onMouseOut={ev => ev.currentTarget.style.background = 'transparent'}
            >
              <td style={{ padding: '10px 14px', color: 'var(--text-secondary)', fontFamily: 'monospace', fontSize: '12px' }}>{i + 1}</td>
              <td style={{ padding: '10px 14px' }}>{badge(e.operation)}</td>
              <td style={{ padding: '10px 14px', fontFamily: 'monospace', color: '#e2e8f0', wordBreak: 'break-all' }}>{e.path || '—'}</td>
              <td style={{ padding: '10px 14px', color: 'var(--text-secondary)', maxWidth: '200px', overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                <span title={e.content}>{e.content || '—'}</span>
              </td>
              <td style={{ padding: '10px 14px', color: 'var(--text-secondary)', fontFamily: 'monospace', fontSize: '12px', whiteSpace: 'nowrap' }}>
                <span style={{ display: 'flex', alignItems: 'center', gap: '5px' }}>
                  <Clock size={12} /> {e.date}
                </span>
              </td>
            </tr>
          ))}
        </tbody>
      </table>
    </div>
  );
}

// ─── Main Page ────────────────────────────────────────────────────────────────
export default function ExplorerPage() {
  const navigate = useNavigate();

  const [activeTab, setActiveTab]   = useState(TAB_EXPLORER);
  const [currentPath, setCurrentPath] = useState('/');
  const [items, setItems]           = useState([]);
  const [loading, setLoading]       = useState(true);
  const [error, setError]           = useState('');
  const [fileContent, setFileContent] = useState(null);
  const [partId, setPartId]         = useState(null);

  useEffect(() => {
    const id = localStorage.getItem('fs_partition_id');
    if (!id) { navigate('/login'); return; }

    // Verify the backend session is still alive
    api.get('/api/session')
      .then(res => {
        if (res.data.active && res.data.partition_id) {
          const activeId = res.data.partition_id;
          localStorage.setItem('fs_partition_id', activeId);
          setPartId(activeId);
          loadDirectory('/', activeId);
        } else {
          // Session expired (backend restarted, console logout, etc.)
          localStorage.removeItem('fs_partition_id');
          navigate('/login');
        }
      })
      .catch(() => {
        // Network error — fallback: try with stored id
        setPartId(id);
        loadDirectory('/', id);
      });
  }, []);

  const loadDirectory = async (path, id = partId) => {
    setLoading(true); setError(''); setFileContent(null);
    try {
      const res = await api.get(`/api/ls?id=${id}&path=${encodeURIComponent(path)}`);
      setItems(res.data);
      setCurrentPath(path);
    } catch (err) {
      if (err.response?.status === 404)
        setError('Disco eliminado o inaccesible. Tu sesión es inválida. Regresa a la consola o inicia sesión nuevamente.');
      else
        setError('Error al cargar el directorio. Puede estar corrupto o faltante.');
    }
    setLoading(false);
  };

  const handleItemClick = async (item) => {
    const nextPath = currentPath === '/' ? `/${item.name}` : `${currentPath}/${item.name}`;
    if (item.type === 'folder') {
      loadDirectory(nextPath);
    } else {
      setLoading(true);
      try {
        const res = await api.get(`/api/cat?id=${partId}&path=${encodeURIComponent(nextPath)}`);
        setFileContent({ name: item.name, content: res.data.content, perm: item.perm });
      } catch (err) {
        setError(err.response?.status === 404 ? 'Disco eliminado o inaccesible.' : 'Error al leer el archivo.');
      }
      setLoading(false);
    }
  };

  const goUp = () => {
    if (fileContent) {
      setFileContent(null);
    } else if (currentPath !== '/') {
      const parts = currentPath.split('/').filter(p => p);
      parts.pop();
      loadDirectory(parts.length === 0 ? '/' : '/' + parts.join('/'));
    }
  };

  const handleLogout = async () => {
    try { await api.post('/api/logout'); } catch (e) {}
    localStorage.removeItem('fs_partition_id');
    navigate('/login');
  };

  if (!partId) return null;

  // ── Tab button style ────────────────────────────────────────────────────────
  const tabStyle = (tab) => ({
    display: 'flex', alignItems: 'center', gap: '8px',
    padding: '9px 18px', borderRadius: '8px', cursor: 'pointer', border: 'none',
    fontWeight: 500, fontSize: '14px', transition: 'all 0.2s',
    background: activeTab === tab ? 'rgba(99,102,241,0.25)' : 'transparent',
    color:      activeTab === tab ? 'var(--accent)'          : 'var(--text-secondary)',
    boxShadow:  activeTab === tab ? '0 0 0 1px rgba(99,102,241,0.5)' : 'none',
  });

  return (
    <div style={{ maxWidth: '1200px', margin: '0 auto', padding: '0 20px' }}>

      {/* ── Header ─────────────────────────────────────────────────────────── */}
      <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: '20px' }}>
        <div>
          <h2 style={{ fontSize: '1.8rem', fontWeight: 600, display: 'flex', alignItems: 'center', gap: '10px' }}>
            <HardDrive color="var(--accent)" size={28} />
            Active Session Explorer
          </h2>
          <div style={{ color: 'var(--text-secondary)', marginTop: '5px', fontSize: '14px' }}>
            Partición activa: <strong style={{ color: 'white' }}>{partId}</strong>
          </div>
        </div>

        <div style={{ display: 'flex', gap: '10px' }}>
          {activeTab === TAB_EXPLORER && (
            <button className="btn btn-outline" onClick={() => loadDirectory(currentPath)}>
              <RefreshCw size={16} /> Refresh
            </button>
          )}
          <button className="btn" style={{ background: 'var(--error)' }} onClick={handleLogout}>
            <LogOut size={16} /> Logout
          </button>
        </div>
      </div>

      {/* ── Tabs ───────────────────────────────────────────────────────────── */}
      <div style={{ display: 'flex', gap: '8px', marginBottom: '16px' }}>
        <button style={tabStyle(TAB_EXPLORER)} onClick={() => setActiveTab(TAB_EXPLORER)}>
          <Folder size={16} /> Navegador de Archivos
        </button>
        <button style={tabStyle(TAB_JOURNALING)} onClick={() => setActiveTab(TAB_JOURNALING)}>
          <BookOpen size={16} /> Bitácora (Journaling)
        </button>
      </div>

      {/* ── Tab: Explorer ──────────────────────────────────────────────────── */}
      {activeTab === TAB_EXPLORER && (
        <div className="glass-panel" style={{ minHeight: '60vh', display: 'flex', flexDirection: 'column', overflow: 'hidden' }}>

          {/* Breadcrumbs */}
          <div style={{ padding: '15px 20px', borderBottom: '1px solid var(--panel-border)', background: 'rgba(0,0,0,0.2)', display: 'flex', alignItems: 'center', gap: '8px' }}>
            <button
              className="btn-outline"
              style={{ border: 'none', padding: '5px', borderRadius: '4px', cursor: (currentPath === '/' && !fileContent) ? 'default' : 'pointer', opacity: (currentPath === '/' && !fileContent) ? 0.5 : 1 }}
              onClick={goUp}
            >
              <CornerLeftUp size={18} />
            </button>

            <div style={{ display: 'flex', alignItems: 'center', gap: '5px', color: 'var(--accent)', fontWeight: 500 }}>
              <span style={{ cursor: 'pointer', color: currentPath === '/' && !fileContent ? 'white' : 'var(--accent)' }} onClick={() => loadDirectory('/')}>
                Root (/)
              </span>
              {currentPath !== '/' && currentPath.split('/').filter(p => p).map((part, i, arr) => (
                <React.Fragment key={i}>
                  <ChevronRight size={14} color="var(--text-secondary)" />
                  <span style={{ cursor: i === arr.length - 1 && !fileContent ? 'default' : 'pointer', color: i === arr.length - 1 && !fileContent ? 'white' : 'var(--accent)' }}>
                    {part}
                  </span>
                </React.Fragment>
              ))}
              {fileContent && (
                <>
                  <ChevronRight size={14} color="var(--text-secondary)" />
                  <span style={{ color: 'white' }}>{fileContent.name}</span>
                </>
              )}
            </div>
          </div>

          {/* Content */}
          <div style={{ padding: '20px', flex: 1, position: 'relative' }}>
            {loading && (
              <div style={{ position: 'absolute', inset: 0, background: 'rgba(15,17,26,0.7)', display: 'flex', justifyContent: 'center', alignItems: 'center', zIndex: 10 }}>
                Cargando…
              </div>
            )}

            {error && (
              <div style={{ display: 'flex', flexDirection: 'column', alignItems: 'center', justifyContent: 'center', height: '100%', gap: '20px' }}>
                <AlertTriangle size={64} color="#f87171" />
                <div style={{ color: '#fca5a5', textAlign: 'center', fontSize: '18px' }}>{error}</div>
                <button className="btn" onClick={() => navigate('/')}>Volver a Consola</button>
              </div>
            )}

            {!loading && !error && fileContent && (
              <div>
                <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', marginBottom: '20px', borderBottom: '1px solid var(--panel-border)', paddingBottom: '10px' }}>
                  <div style={{ display: 'flex', alignItems: 'center', gap: '10px' }}>
                    <FileText color="var(--success)" />
                    <h3 style={{ margin: 0 }}>{fileContent.name}</h3>
                  </div>
                  {fileContent.perm && (
                    <div style={{ display: 'flex', alignItems: 'center', gap: '5px', fontSize: '13px', color: 'var(--text-secondary)', background: 'rgba(255,255,255,0.05)', padding: '5px 10px', borderRadius: '4px' }}>
                      <Shield size={14} /> Perm: {fileContent.perm}
                    </div>
                  )}
                </div>
                <pre className="terminal-font" style={{ background: 'rgba(0,0,0,0.3)', padding: '20px', borderRadius: '8px', overflowX: 'auto', whiteSpace: 'pre-wrap', color: '#e2e8f0', fontSize: '14px', border: '1px solid var(--panel-border)' }}>
                  {fileContent.content}
                </pre>
              </div>
            )}

            {!loading && !error && !fileContent && (
              <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fill, minmax(120px, 1fr))', gap: '20px' }}>
                {items.length === 0
                  ? <div style={{ color: 'var(--text-secondary)' }}>El directorio está vacío</div>
                  : items.map((item, i) => (
                    <div
                      key={i}
                      onClick={() => handleItemClick(item)}
                      style={{ display: 'flex', flexDirection: 'column', alignItems: 'center', gap: '10px', padding: '15px', borderRadius: '8px', cursor: 'pointer', transition: 'background 0.2s', position: 'relative' }}
                      onMouseOver={e => e.currentTarget.style.background = 'rgba(255,255,255,0.05)'}
                      onMouseOut={e => e.currentTarget.style.background = 'transparent'}
                    >
                      {item.type === 'folder'
                        ? <Folder size={48} color="#60a5fa" fill="rgba(96,165,250,0.2)" />
                        : <FileText size={48} color="var(--text-secondary)" />
                      }
                      <span style={{ fontSize: '14px', textAlign: 'center', wordBreak: 'break-all' }}>{item.name}</span>
                      {item.perm && (
                        <span style={{ position: 'absolute', bottom: '2px', fontSize: '10px', color: 'var(--text-secondary)', background: 'rgba(0,0,0,0.4)', padding: '2px 4px', borderRadius: '3px' }}>
                          {item.perm}
                        </span>
                      )}
                    </div>
                  ))
                }
              </div>
            )}
          </div>
        </div>
      )}

      {/* ── Tab: Journaling ────────────────────────────────────────────────── */}
      {activeTab === TAB_JOURNALING && (
        <div className="glass-panel" style={{ minHeight: '60vh', overflow: 'hidden' }}>
          <div style={{ padding: '15px 20px', borderBottom: '1px solid var(--panel-border)', background: 'rgba(0,0,0,0.2)', display: 'flex', alignItems: 'center', justifyContent: 'space-between' }}>
            <div style={{ display: 'flex', alignItems: 'center', gap: '10px', color: 'var(--accent)', fontWeight: 500 }}>
              <BookOpen size={18} /> Bitácora de Transacciones EXT3
            </div>
            <span style={{ fontSize: '12px', color: 'var(--text-secondary)' }}>
              Partición: <strong style={{ color: 'white' }}>{partId}</strong>
            </span>
          </div>
          <div style={{ padding: '20px' }}>
            <JournalingTable key={activeTab} partId={partId} />
          </div>
        </div>
      )}

    </div>
  );
}
