import React, { useState, useEffect } from 'react';
import { useNavigate } from 'react-router-dom';
import { LogIn, User, Lock, Database, Loader } from 'lucide-react';
import api from '../api';

export default function LoginPage() {
  const [form, setForm]     = useState({ user: '', pass: '', id: '' });
  const [loading, setLoading] = useState(true);
  const [error, setError]   = useState('');
  const navigate = useNavigate();

  useEffect(() => {
    api.get('/api/session')
      .then(res => {
        if (res.data.active && res.data.partition_id) {
          localStorage.setItem('fs_partition_id', res.data.partition_id);
          navigate('/explorer');
        } else {
          localStorage.removeItem('fs_partition_id');
          setLoading(false);
        }
      })
      .catch(() => {
        localStorage.removeItem('fs_partition_id');
        setLoading(false);
      });
  }, []);

  const handleLogin = async (e) => {
    e.preventDefault();
    if (!form.user || !form.pass || !form.id) {
      setError('Complete los campos.');
      return;
    }

    setLoading(true);
    setError('');
    try {
      await api.post('/api/logout').catch(() => {});
      const res = await api.post('/api/login', {
        user: form.user,
        pass: form.pass,
        id:   form.id,
      });

      if (res.data.success) {
        localStorage.setItem('fs_partition_id', form.id);
        navigate('/explorer');
      } else {
        setError(res.data.message || 'Error.');
        setLoading(false);
      }
    } catch (err) {
      const msg = err.response?.data?.message;
      setError(msg || 'Error de red.');
      setLoading(false);
    }
  };

  if (loading) {
    return (
      <div style={{ display: 'flex', justifyContent: 'center', alignItems: 'center', height: 'calc(100vh - 150px)', flexDirection: 'column', gap: '16px' }}>
        <Loader size={40} color="var(--accent)" style={{ animation: 'spin 1s linear infinite' }} />
        <p style={{ color: 'var(--text-secondary)' }}>Cargando...</p>
        <style>{`@keyframes spin { from { transform: rotate(0deg); } to { transform: rotate(360deg); } }`}</style>
      </div>
    );
  }

  return (
    <div style={{ display: 'flex', justifyContent: 'center', alignItems: 'center', height: 'calc(100vh - 150px)' }}>
      <div className="glass-panel" style={{ padding: '40px', width: '100%', maxWidth: '400px', textAlign: 'center' }}>

        <div style={{ background: 'rgba(99, 102, 241, 0.2)', width: '64px', height: '64px', borderRadius: '50%', display: 'flex', justifyContent: 'center', alignItems: 'center', margin: '0 auto 20px auto' }}>
          <LogIn size={32} color="var(--accent)" />
        </div>

        <h2 style={{ marginBottom: '10px', fontSize: '1.8rem' }}>Login</h2>
        <p style={{ color: 'var(--text-secondary)', marginBottom: '30px' }}>Login al sistema</p>

        {error && (
          <div style={{ background: 'rgba(239, 68, 68, 0.2)', color: '#fca5a5', padding: '10px', borderRadius: '8px', marginBottom: '20px', fontSize: '14px', whiteSpace: 'pre-wrap', textAlign: 'left' }}>
            {error}
          </div>
        )}

        <form onSubmit={handleLogin} style={{ display: 'flex', flexDirection: 'column', gap: '15px' }}>

          <div style={{ position: 'relative' }}>
            <User size={18} style={{ position: 'absolute', left: '15px', top: '14px', color: 'var(--text-secondary)' }} />
            <input
              type="text"
              className="input-field"
              style={{ paddingLeft: '45px' }}
              placeholder="Usuario"
              value={form.user}
              onChange={e => setForm({ ...form, user: e.target.value })}
            />
          </div>

          <div style={{ position: 'relative' }}>
            <Lock size={18} style={{ position: 'absolute', left: '15px', top: '14px', color: 'var(--text-secondary)' }} />
            <input
              type="password"
              className="input-field"
              style={{ paddingLeft: '45px' }}
              placeholder="Contraseña"
              value={form.pass}
              onChange={e => setForm({ ...form, pass: e.target.value })}
            />
          </div>

          <div style={{ position: 'relative' }}>
            <Database size={18} style={{ position: 'absolute', left: '15px', top: '14px', color: 'var(--text-secondary)' }} />
            <input
              type="text"
              className="input-field"
              style={{ paddingLeft: '45px' }}
              placeholder="ID"
              value={form.id}
              onChange={e => setForm({ ...form, id: e.target.value })}
            />
          </div>

          <button type="submit" className="btn" style={{ width: '100%', justifyContent: 'center', marginTop: '10px' }}>
            Login
          </button>

        </form>
      </div>
    </div>
  );
}
