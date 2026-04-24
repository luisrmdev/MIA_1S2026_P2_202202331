import React, { useState, useRef, useEffect } from 'react';
import { Terminal as TerminalIcon, Send, FileText, Trash2 } from 'lucide-react';
import api from '../api';

const STORAGE_KEY = 'console_output';
const INITIAL_MSG  = 'C++Disk-2.0 Terminal Ready. Type your commands...\n';

export default function ConsolePage() {
  const [output, setOutput] = useState(() => localStorage.getItem(STORAGE_KEY) ?? INITIAL_MSG);
  const [input, setInput]   = useState('');
  const [loading, setLoading] = useState(false);
  const scrollRef = useRef(null);

  // Persist output whenever it changes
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
      e.target.value = null; // reset
    };
    reader.readAsText(file);
  };

  return (
    <div style={{ maxWidth: '1000px', margin: '0 auto', padding: '0 20px', height: 'calc(100vh - 100px)', display: 'flex', flexDirection: 'column' }}>
      
      <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', marginBottom: '15px' }}>
        <h2 style={{ display: 'flex', alignItems: 'center', gap: '10px', fontSize: '1.5rem', fontWeight: 600 }}>
          <TerminalIcon color="var(--accent)" /> Console Subsystem
        </h2>
        <div style={{ display: 'flex', gap: '10px' }}>
          <label className="btn btn-outline" style={{ cursor: 'pointer' }}>
            <FileText size={18} /> Run Script
            <input type="file" style={{ display: 'none' }} accept=".mia,.txt" onChange={handleFileUpload} />
          </label>
          <button className="btn btn-outline" onClick={clearConsole} title="Limpiar consola">
            <Trash2 size={18} /> Clear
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
          <span className="terminal-font" style={{ color: 'var(--accent)', alignSelf: 'center', fontSize: '1.2rem' }}>$</span>
          <input 
            type="text"
            className="terminal-font"
            style={{ flex: 1, background: 'transparent', border: 'none', color: 'white', outline: 'none', fontSize: '15px' }}
            value={input}
            onChange={e => setInput(e.target.value)}
            onKeyDown={handleKeyDown}
            placeholder="Enter command..."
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
