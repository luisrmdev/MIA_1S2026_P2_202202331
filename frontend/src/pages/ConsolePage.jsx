import React, { useState, useRef, useEffect } from 'react';
import { Send } from 'lucide-react';
import api from '../api';

const STORAGE_KEY = 'console_output_v2'; // Changed key to force reset
const INITIAL_MSG  = 'Consola lista.\n';

export default function ConsolePage() {
  const [output, setOutput] = useState(() => {
    const stored = localStorage.getItem(STORAGE_KEY);
    if (!stored || stored.includes('C++Disk-2.0')) return INITIAL_MSG;
    return stored;
  });
  
  const [input, setInput]   = useState('');
  const [loading, setLoading] = useState(false);
  const scrollRef = useRef(null);

  useEffect(() => {
    localStorage.setItem(STORAGE_KEY, output);
    if (scrollRef.current) scrollRef.current.scrollTop = scrollRef.current.scrollHeight;
  }, [output]);

  const clearConsole = () => {
    const fresh = INITIAL_MSG;
    setOutput(fresh);
    localStorage.setItem(STORAGE_KEY, fresh);
  };

  const executeCommand = async (cmdStr) => {
    if (!cmdStr.trim()) return;
    setOutput(prev => prev + `\n$ ${cmdStr}\n`);
    setLoading(true);
    try {
      const res = await api.post('/execute', { command: cmdStr });
      setOutput(prev => prev + res.data.output);
    } catch (err) {
      setOutput(prev => prev + `\nError: ${err.message}\n`);
    }
    setLoading(false);
  };

  const handleKeyDown = (e) => {
    if (e.key === 'Enter') {
      executeCommand(input);
      setInput('');
    }
  };

  const handleFileUpload = (e) => {
    const file = e.target.files[0];
    if (!file) return;
    const reader = new FileReader();
    reader.onload = (evt) => {
      executeCommand(evt.target.result);
      e.target.value = null;
    };
    reader.readAsText(file);
  };

  const btnStyle = {
    width: '120px',
    height: '40px',
    display: 'flex',
    alignItems: 'center',
    justifyContent: 'center',
    fontSize: '14px',
    cursor: 'pointer',
    border: '1px solid var(--border-color)',
    borderRadius: '8px',
    background: 'var(--bg-secondary)',
    color: 'var(--text-primary)',
    transition: 'all 0.2s'
  };

  return (
    <div style={{ maxWidth: '1000px', margin: '0 auto', padding: '0 20px', height: 'calc(100vh - 100px)', display: 'flex', flexDirection: 'column' }}>
      
      <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: '15px' }}>
        <h2 style={{ fontSize: '1.5rem', fontWeight: 600 }}>
          Terminal
        </h2>
        <div style={{ display: 'flex', gap: '10px' }}>
          <label style={btnStyle}>
            Script
            <input type="file" style={{ display: 'none' }} accept=".mia,.txt" onChange={handleFileUpload} />
          </label>
          <button style={{ ...btnStyle, border: '1px solid var(--border-color)' }} onClick={clearConsole}>
            Limpiar
          </button>
        </div>
      </div>

      <div className="glass-panel" style={{ flex: 1, display: 'flex', flexDirection: 'column', overflow: 'hidden' }}>
        <div 
          ref={scrollRef}
          className="terminal-font"
          style={{ flex: 1, padding: '20px', overflowY: 'auto', whiteSpace: 'pre-wrap', color: '#a7f3d0', fontSize: '14px', lineHeight: 1.5 }}
        >
          {output}
        </div>

        <div style={{ padding: '15px', borderTop: '1px solid var(--panel-border)', background: 'rgba(0,0,0,0.3)', display: 'flex', gap: '10px' }}>
          <input 
            type="text"
            className="terminal-font"
            style={{ flex: 1, background: 'transparent', border: 'none', color: 'white', outline: 'none', fontSize: '15px' }}
            value={input}
            onChange={e => setInput(e.target.value)}
            onKeyDown={handleKeyDown}
            placeholder="Comando..."
            disabled={loading}
            autoFocus
          />
          <button className="btn" onClick={() => { executeCommand(input); setInput(''); }} disabled={loading}>
            <Send size={16} />
          </button>
        </div>
      </div>
    </div>
  );
}
